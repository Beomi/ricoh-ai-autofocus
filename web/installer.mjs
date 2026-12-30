// SPDX-License-Identifier: AGPL-3.0-only
// Paths always come from the build-time allowlist, never from a ZIP or a card.
const boot = 'SCRIPT/STARTUP.TTL'
const state = 'GRKIT/STATE.TXT'
const activation = ['DEVELOP.MOD', '00078560.636']
const roots = ['SCRIPT', 'GRKIT', ...activation]

export function fail(code, detail = '') {
  throw Object.assign(new Error(code), { codeName: code, detail })
}

export async function digest(data) {
  const hash = await crypto.subtle.digest('SHA-256', data)
  return Array.from(new Uint8Array(hash), n => n.toString(16).padStart(2, '0')).join('')
}

async function find(dir, path) {
  const parts = path.split('/')
  const name = parts.pop()
  for (const part of parts) dir = await dir.getDirectoryHandle(part)
  return dir.getFileHandle(name)
}

async function read(handle) {
  const file = await handle.getFile()
  if (file.size > 2 * 1024 ** 2) fail('invalid', handle.name)
  return new Uint8Array(await file.arrayBuffer())
}

export async function fromFolder(dir, ref) {
  const files = {}
  for (const path of [...Object.keys(ref.payload), ...activation]) {
    try {
      files[path] = await read(await find(dir, path))
    } catch (error) {
      if (error.name !== 'NotFoundError') throw error
      if (!activation.includes(path)) fail('missing', path)
    }
  }
  return files
}

// Only called after matching an entire archive's pinned SHA-256. Both known
// ZIPs have standard local headers, no data descriptors and no encryption.
async function members(buffer, names) {
  const data = new DataView(buffer)
  const files = {}
  let i = 0
  while (data.getUint32(i, true) === 0x04034b50) {
    const flags = data.getUint16(i + 6, true)
    const method = data.getUint16(i + 8, true)
    const size = data.getUint32(i + 18, true)
    const length = data.getUint16(i + 26, true)
    const start = i + 30 + length + data.getUint16(i + 28, true)
    const path = new TextDecoder().decode(new Uint8Array(buffer, i + 30, length))
    if (flags & 9 || start + size > buffer.byteLength) fail('archive')
    i = start + size
    const name = names.find(key => path === 'SD_ROOT/' + key)
    if (!name) continue
    const bytes = new Uint8Array(buffer, start, size)
    if (method === 0) files[name] = bytes
    else if (method === 8) {
      const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('deflate-raw'))
      files[name] = new Uint8Array(await new Response(stream).arrayBuffer())
    } else fail('archive')
    if (Object.keys(files).length === names.length) return files
  }
  fail('archive')
}

export async function fromZip(file, ref) {
  if (file.size > 16 * 1024 ** 2) fail('archive')
  const buffer = await file.arrayBuffer()
  if (await digest(buffer) !== ref.sd13_archive_sha256) {
    fail('archive')
  }
  return members(buffer, Object.keys(ref.payload))
}

export async function plan(files, ref, mode, enable) {
  if (!Object.hasOwn(ref.settings, mode)) fail('invalid')
  const paths = Object.keys(ref.payload).filter(path => path !== boot)
  // Finish and verify all dependencies before making startup visible.
  paths.push(state, boot)
  if (enable) paths.push(...activation)
  const setting = ref.settings[mode]
  const entries = []
  for (const path of paths) {
    const bytes = path === state ? new TextEncoder().encode(setting.text) : files[path]
    const hash = path === state ? setting.hash : ref.payload[path] ?? ref.grkit_files[path]
    if (!bytes) fail('missing', path)
    if (await digest(bytes) !== hash) fail('invalid', path)
    entries.push({ path, bytes, hash })
  }
  return entries
}

export async function preflight(root) {
  let dcim = false
  for await (const entry of root.values()) {
    const key = entry.name.toUpperCase().trimEnd()
    if (key.endsWith('.BIN')) fail('firmware', entry.name)
    if (roots.some(name => key === name || key === '._' + name)) fail('conflict', entry.name)
    if (key === 'DCIM' && entry.kind === 'directory') dcim = true
  }
  if (!dcim) fail('root')
}

async function absent(dir, name) {
  try {
    await dir.getFileHandle(name)
  } catch (error) {
    if (error.name === 'NotFoundError') return
    throw error
  }
  fail('conflict', name)
}

async function check(handle, hash, path) {
  if (await digest(await read(handle)) !== hash) fail('readback', path)
}

// Only remove our own matching files and empty directories. Never recurse
// into a card during cleanup, even after a disconnect or another tab's edit.
async function rollback(created) {
  let clean = true
  for (const { dir, name, handle, hash } of created.reverse()) {
    try {
      if (hash) {
        const current = await dir.getFileHandle(name)
        if (!await current.isSameEntry(handle)) fail('changed')
        const bytes = await read(current)
        if (bytes.length && await digest(bytes) !== hash) fail('changed')
      } else if (!await (await dir.getDirectoryHandle(name)).isSameEntry(handle)) fail('changed')
      await dir.removeEntry(name)
    } catch {
      clean = false
    }
  }
  return clean
}

export async function install(root, files, ref, mode, enable, progress) {
  const entries = await plan(files, ref, mode, enable)
  await preflight(root)
  const dirs = new Map([['', root]])
  const created = []
  const total = entries.length * 2
  let done = 0
  try {
    for (const { path, bytes, hash } of entries) {
      const parts = path.split('/')
      const name = parts.pop()
      let dir = root
      let prefix = ''
      progress('writing', path, done, total)
      for (const part of parts) {
        prefix += '/' + part
        if (!dirs.has(prefix)) {
          await absent(dir, part)
          const handle = await dir.getDirectoryHandle(part, { create: true })
          created.push({ dir, name: part, handle })
          dirs.set(prefix, handle)
        }
        dir = dirs.get(prefix)
      }
      await absent(dir, name)
      const handle = await dir.getFileHandle(name, { create: true })
      created.push({ dir, name, handle, hash })
      const stream = await handle.createWritable({ mode: 'exclusive' })
      try {
        await stream.write(bytes)
        await stream.close()
      } catch (error) {
        await stream.abort().catch(() => {})
        throw error
      }
      await check(handle, hash, path)
      done++
    }
    for (const { path, hash } of entries) {
      progress('checking', path, done, total)
      await check(await find(root, path), hash, path)
      done++
    }
    for await (const entry of root.values()) {
      if (entry.name.toUpperCase().trimEnd().endsWith('.BIN')) fail('firmware', entry.name)
    }
    progress('checking', '', done, total)
    return entries.length
  } catch (cause) {
    const clean = await rollback(created)
    throw Object.assign(new Error('write', { cause }), { codeName: clean ? 'rolledBack' : 'partial' })
  }
}

// Official ZIP input is not trusted. Inspect the central directory only,
// select exactly one expected file, and cap both input and inflated output.
const firmwareSize = 38917288

async function firmwareMember(buffer) {
  const data = new DataView(buffer)
  const word = i => data.getUint16(i, true)
  const long = i => data.getUint32(i, true)
  const end = buffer.byteLength - 22
  let eocd = end
  while (eocd >= 0 && eocd >= end - 65535 &&
         (long(eocd) !== 0x06054b50 || word(eocd + 20) !== end - eocd)) eocd--
  if (eocd < 0 || eocd < end - 65535 || long(eocd + 4) || word(eocd + 10) > 4096) fail('badFirmware')
  let pos = long(eocd + 16)
  if (pos + long(eocd + 12) !== eocd) fail('badFirmware')
  let result
  for (let n = 0; n < word(eocd + 10); n++) {
    if (long(pos) !== 0x02014b50) fail('badFirmware')
    const length = word(pos + 28)
    const path = new TextDecoder().decode(new Uint8Array(buffer, pos + 46, length))
    if (path.split('/').pop().toLowerCase() === 'fwdc248b.bin') {
      const local = long(pos + 42)
      const method = word(pos + 10)
      const start = local + 30 + word(local + 26) + word(local + 28)
      const size = long(pos + 20)
      if (result || long(pos + 24) !== firmwareSize || (word(pos + 8) & 1) ||
          (long(pos + 38) >>> 28) === 10 || long(local) !== 0x04034b50 ||
          start + size > long(eocd + 16) || ![0, 8].includes(method)) fail('badFirmware')
      result = { start, size, method }
    }
    pos += 46 + length + word(pos + 30) + word(pos + 32)
  }
  if (!result || pos !== eocd) fail('badFirmware')
  const { start, size, method } = result
  if (!method) return buffer.slice(start, start + size)
  const stream = new Blob([new Uint8Array(buffer, start, size)]).stream()
    .pipeThrough(new DecompressionStream('deflate-raw'))
  const bytes = new Uint8Array(firmwareSize)
  let written = 0
  for await (const chunk of stream) {
    bytes.set(chunk, written)
    written += chunk.length
  }
  if (written !== firmwareSize) fail('badFirmware')
  return bytes.buffer
}

export async function firmwareInput(file, ref) {
  if (file.size > 128 * 1024 ** 2) fail('badFirmware')
  let buffer = await file.arrayBuffer()
  if (file.name.toLowerCase().endsWith('.zip')) {
    try {
      buffer = await firmwareMember(buffer)
    } catch {
      fail('badFirmware')
    }
  }
  if (buffer.byteLength !== firmwareSize || await digest(buffer) !== ref.firmware_sha256) fail('badFirmware')
  return buffer
}
