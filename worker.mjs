// SPDX-License-Identifier: AGPL-3.0-only
import { compile, grkit, unpack } from './compile.mjs'
import assembler from './llvm-mc.mjs'
import linker from './lld.mjs'
import { digest } from './installer.mjs'

// Normalize the non-executable .comment field to the existing CLI build.
// LLVM 19.1.7 LLD explicitly supports reproducible strings via LLD_VERSION.
const version = 'Linker: LLD 19.1.7 (https://github.com/ziglang/zig-bootstrap de1b01a8c1dddf75a560123ac1c2ab182b4830da)'

export async function llvm(mc, lld) {
  const [asmModule, linkModule] = await Promise.all([WebAssembly.compile(mc), WebAssembly.compile(lld)])
  // LLVM uses process-global options. Start each invocation with fresh globals
  // and MEMFS, reusing the compiled WebAssembly.Module across translation units.
  async function invoke(factory, module, files, args) {
    const diagnostics = []
    const tool = await factory({
      noInitialRun: true,
      preRun: [runtime => { if (factory === linker) runtime.ENV.LLD_VERSION = version }],
      printErr: line => diagnostics.push(line),
      instantiateWasm(imports, done) {
        const instance = new WebAssembly.Instance(module, imports)
        done(instance, module)
        return instance.exports
      },
    })
    for (const [name, data] of Object.entries(files)) tool.FS.writeFile(name, data)
    const status = tool.callMain([...args, '-o', 'out'])
    if (status !== 0) throw Error(diagnostics.join('\n').slice(0, 1000) || 'Compiler failed')
    return tool.FS.readFile('out')
  }
  return [
    (name, source, includes) => {
      const target = ['linux', 'fast', 'head', 'backend'].includes(name) ? 'armv7-linux-gnueabi' : 'armv7-none-eabi'
      return invoke(assembler, asmModule, { ...includes, 'unit.s': source },
        ['-triple=' + target, '-filetype=obj', 'unit.s'])
    },
    (name, files, args) => invoke(linker, linkModule, files, ['-flavor', 'gnu', ...args]),
  ]
}

async function asset(name, hashes) {
  const response = await fetch(new URL(name + '.gz', import.meta.url), { credentials: 'omit' })
  if (!response.ok) throw Error(name)
  // Some static hosts decode the gzip transfer automatically.
  const bytes = new Uint8Array(await response.arrayBuffer())
  const data = bytes[0] === 0x1f && bytes[1] === 0x8b
    ? await new Response(new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer()
    : bytes.buffer
  if (await digest(data) !== hashes[name]) throw Error('Asset integrity')
  return data
}

if (typeof self !== 'undefined') self.onmessage = async ({ data }) => {
  const progress = (step, percent) => self.postMessage({ step, percent })
  try {
    const { firmware, hashes, expected } = data
    const gr = grkit((await WebAssembly.instantiate(await asset('grkit.wasm', hashes))).instance)
    if (!firmware) {
      self.postMessage({ files: unpack(gr(4)) })
      return
    }
    if (await digest(firmware) !== expected) throw Error('Firmware integrity')
    progress('LLVM', 5)
    const [mc, lld, source] = await Promise.all(
      ['llvm-mc.wasm', 'lld.wasm', 'assembly.json'].map(name => asset(name, hashes)))
    progress('WebAssembly', 10)
    const [assemble, link] = await llvm(mc, lld)
    const ir = JSON.parse(new TextDecoder().decode(source))
    const files = await compile(new Uint8Array(firmware), ir, gr, assemble, link, progress)
    self.postMessage({ files })
  } catch (error) {
    console.error(error)
    self.postMessage({ error: true })
  }
}
