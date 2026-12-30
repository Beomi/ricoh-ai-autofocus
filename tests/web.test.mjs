// SPDX-License-Identifier: AGPL-3.0-only
import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { digest, firmwareInput, fromZip, install, plan, preflight } from '../web/installer.mjs'

const release = JSON.parse(readFileSync(new URL('../reference.json', import.meta.url)))
const bytes = value => new TextEncoder().encode(value)
const files = {}
const ref = { payload: {}, settings: {}, grkit_files: {} }
for (const key of [...Object.keys(release.payload), '00078560.636', 'DEVELOP.MOD']) {
  files[key] = bytes(key)
  const group = key.startsWith('SCRIPT/') ? ref.payload : ref.grkit_files
  group[key] = await digest(files[key])
}
for (const [mode, value] of Object.entries({ B: 3, M: 4 })) {
  const text = '55959817\r\n' + value + '\r\n'
  ref.settings[mode] = { text, hash: await digest(bytes(text)) }
}

class Entry {
  constructor(name, kind, options) {
    this.name = name
    this.kind = kind
    this.options = options
    this.data = bytes('')
    this.entries = new Map()
  }
  async *values() {
    assert.notEqual(this.name, 'DCIM')
    yield* this.entries.values()
  }
  get(name, kind, { create = false } = {}) {
    assert.notEqual(this.name, 'DCIM')
    if (!this.entries.has(name)) {
      if (!create) throw new DOMException('Missing', 'NotFoundError')
      this.entries.set(name, new Entry(name, kind, this.options))
    }
    const item = this.entries.get(name)
    if (item.kind !== kind) throw new DOMException('Type mismatch', 'TypeMismatchError')
    return item
  }
  getDirectoryHandle(name, opts) { return this.get(name, 'directory', opts) }
  getFileHandle(name, opts) { return this.get(name, 'file', opts) }
  isSameEntry(other) { return this === other }
  getFile() { return new Blob([this.data]) }
  removeEntry(name, opts) {
    assert.equal(opts, undefined)
    assert.equal(this.entries.get(name).entries.size, 0)
    this.entries.delete(name)
  }
  createWritable() {
    const options = this.options
    return {
      write: data => {
        if (options.failAt === this.name) throw new DOMException('Full', 'QuotaExceededError')
        this.data = options.corrupt === this.name ? bytes('changed') : data
      },
      close: () => options.order.push(this.name),
      abort: async () => {},
    }
  }
}
function card(opts = {}) {
  const root = new Entry('card', 'directory', { order: [], ...opts })
  root.getDirectoryHandle('DCIM', { create: true })
  root.getFileHandle('keep.txt', { create: true }).data = bytes('unrelated')
  return root
}
const checkUntouched = root => {
  assert.deepEqual([...root.entries.keys()], ['DCIM', 'keep.txt'])
  assert.deepEqual(root.entries.get('keep.txt').data, bytes('unrelated'))
}
const apply = (root, mode = 'B', first = true) => install(root, files, ref, mode, first, () => {})

for (const mode of ['B', 'M']) {
  for (const first of [true, false]) {
    test(`${mode} activation=${first} with verified read-back`, async () => {
      const root = card()
      assert.equal(await apply(root, mode, first), first ? 15 : 13)
      const order = root.options.order
      assert.deepEqual(order.slice(-1 - 2 * first), ['STARTUP.TTL', ...(first ? ['DEVELOP.MOD', '00078560.636'] : [])])
      const state = root.getDirectoryHandle('GRKIT').getFileHandle('STATE.TXT')
      assert.deepEqual(state.data, bytes(ref.settings[mode].text))
      await assert.rejects(apply(root), { codeName: 'conflict' })
    })
  }
}
test('reject corrupt source, missing activation and bad modes before writing', async () => {
  const root = card()
  await assert.rejects(install(root, { ...files, 'SCRIPT/GRKIT/CORE.BIN': bytes('bad') }, ref, 'B', true, () => {}), { codeName: 'invalid' })
  await assert.rejects(plan({ ...files, 'DEVELOP.MOD': null }, ref, 'M', true), { codeName: 'missing' })
  await assert.rejects(apply(root, 'X'), { codeName: 'invalid' })
  checkUntouched(root)
})
test('root files, case variants and existing installs are protected', async () => {
  for (const name of ['fwdc248b.Bin', 'script', 'Grkit', '._GrKit', '00078560.636', 'develop.mod']) {
    const root = card()
    root.getFileHandle(name, { create: true })
    await assert.rejects(apply(root), { codeName: name.endsWith('Bin') ? 'firmware' : 'conflict' })
    assert.equal(root.options.order.length, 0)
  }
  await assert.rejects(preflight(new Entry('home', 'directory', {})), { codeName: 'root' })
})
test('failed activation rolls back only new entries', async () => {
  const root = card({ failAt: '00078560.636' })
  await assert.rejects(apply(root), { codeName: 'rolledBack' })
  checkUntouched(root)
})
test('never remove changed data during rollback', async () => {
  const root = card({ corrupt: 'TENAF.GRM' })
  await assert.rejects(apply(root), { codeName: 'partial' })
  assert.ok(!root.options.order.includes('STARTUP.TTL'))
  const dir = root.getDirectoryHandle('SCRIPT').getDirectoryHandle('GRKIT').getDirectoryHandle('MODULES')
  assert.deepEqual(dir.getFileHandle('TENAF.GRM').data, bytes('changed'))
})
test('second pass detects later corruption before success', async () => {
  const root = card()
  await assert.rejects(install(root, files, ref, 'B', true, stage => {
    if (stage === 'checking') root.getDirectoryHandle('GRKIT').getFileHandle('STATE.TXT').data = bytes('bad')
  }), { codeName: 'partial' })
  assert.ok(!root.entries.has('SCRIPT'))
})
test('reject malformed ZIPs and wrong firmware without unpacking unknown packages', async () => {
  for (const name of ['a.zip', 'fwdc248b.bin']) {
    const file = new File([bytes('not a package')], name)
    await assert.rejects(firmwareInput(file, release), { codeName: 'badFirmware' })
    await assert.rejects(fromZip(file, release), { codeName: 'archive' })
  }
})
