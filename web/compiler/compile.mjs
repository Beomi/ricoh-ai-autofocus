// SPDX-License-Identifier: AGPL-3.0-only
// GRKit 1.8.2 compiler adapter. No network access, no card handles.
export function grkit(instance) {
  const api = instance.exports
  return (step, ...args) => {
    args.forEach((data, i) => {
      const offset = api.reserve(i, data.byteLength)
      new Uint8Array(api.memory.buffer, offset, data.byteLength).set(data)
    })
    const offset = api.run(step)
    return new Uint8Array(api.memory.buffer, offset, api.output_len()).slice()
  }
}

export function unpack(packed) {
  const files = {}
  const view = new DataView(packed.buffer, packed.byteOffset, packed.length)
  for (let i = 0; i < packed.length;) {
    const end = packed.indexOf(0, i)
    if (end < 0) throw Error('Bad package name')
    const name = new TextDecoder().decode(packed.subarray(i, end))
    const size = view.getUint32(end + 1, true)
    i = end + 5
    if (i + size > packed.length) throw Error('Bad package length')
    files[name] = packed.slice(i, i + size)
    i += size
  }
  return files
}

// Same identification mask as GRKit crates/grkit-build/src/relocation.rs.
// Only used for the 450 fixed comparison windows of the verified 1.21 file.
function mask(word) {
  if (((word >>> 25) & 7) === 5) return word & 0xff000000
  if (word >= 0x53000000 && word < 0x56000000) return 0x5a5a5a5a
  const opcode = word & 0x0ff00000
  return opcode === 0x03000000 || opcode === 0x03400000 ? word & 0xfff0f000 : word
}

function bind(image, { sources, windows, inputs }) {
  function read(address, length) {
    const base = address >= 0x55000000 ? address - 0x55000000 + 0x543b4900 : address
    return new Uint8Array(image.buffer, image.byteOffset + base - 0x53000000, length)
  }
  const data = {
    stock_record: read(0x5501bd58, 84),
    stock_tables: new Uint8Array(456 * 3),
    relocation_words: new Uint8Array(165696),
  }
  const words = new DataView(data.relocation_words.buffer)
  let offset = 0
  for (const [address, count] of windows) {
    const raw = read(address, count * 4)
    const view = new DataView(raw.buffer, raw.byteOffset, raw.length)
    for (let n = 0; n < raw.length; n += 4) {
      words.setUint32(offset, mask(view.getUint32(n, true)), true)
      offset += 4
    }
  }
  if (offset !== words.byteLength) throw Error('GR IV layout mismatch')
  for (const [i, addr] of [0x55054800, 0x55054554, 0x55053ce4].entries()) {
    data.stock_tables.set(read(addr, 456), i * 456)
  }
  for (const [key, address] of Object.entries(inputs)) data[key] = read(address, 4)
  const code = { ...sources }
  for (const key of ['menu-asm.s', 'picture-asm.s']) {
    code[key] = code[key].replace(/INPUT_(0x[\da-f]+)/gi, (_, addr) => {
      const raw = read(Number(addr), 4)
      return '0x' + new DataView(raw.buffer, raw.byteOffset, 4).getUint32(0, true).toString(16)
    })
  }
  return { data, code }
}

export async function compile(firmware, ir, run, assemble, link, progress) {
  const { data, code } = bind(run(0, firmware), ir)
  async function object(name) {
    const includes = ['linux', 'fast'].includes(name) ? data : {}
    return assemble(name, code[name + '.s'], includes)
  }
  async function component(name, units, args) {
    const objects = {}
    for (const unit of units) objects[unit + '.o'] = await object(unit)
    const script = name + '.ld'
    return link(name, { ...objects, [script]: code[script] }, [...args, '-T', script, ...Object.keys(objects)])
  }
  for (const [i, [part, units]] of [
    ['processing', ['processing-asm']],
    ['menu', ['menu', 'menu-asm']],
    ['framing', ['framing', 'framing-asm', 'picture', 'picture-asm']],
  ].entries()) {
    progress(part, 15 + i * 12)
    const elf = await component(part, units, ['--pic-veneer', '--emit-relocs'])
    data['after_' + i] = run(1, elf)
  }
  progress('TENAF', 55)
  const mod = run(2, await component('tenaf', ['tenaf0', 'tenaf1'], ['--emit-relocs']))
  progress('CORE', 68)
  const core = await link('linux', { 'module.o': await object('linux') },
    ['-m', 'armelf_linux_eabi', '-static', '-e', '_start', '--build-id=none', '-Ttext=0x10000', 'module.o'])
  progress('GRKit', 82)
  const fast = await component('fast', ['head', 'fast', 'backend'],
    ['-m', 'armelf_linux_eabi', '-static', '--build-id=none', '--oformat=binary'])
  progress('SD_ROOT', 97)
  return unpack(run(3, core, fast, mod))
}
