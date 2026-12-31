// SPDX-License-Identifier: AGPL-3.0-only
// Smoke-test the built site with desktop Chrome. No HTTP server, network or physical card.
import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync, readdirSync } from 'node:fs'
import { resolve } from 'node:path'
import { createRequire } from 'node:module'

const { chromium } = createRequire(import.meta.url)('playwright-core')
const source = process.argv[2]
if (!source) throw Error('Supply the official firmware BIN or ZIP')
const ref = JSON.parse(readFileSync('reference.json'))
const browser = await chromium.launch({ channel: 'chrome' })
const allowed = new Set(readdirSync('dist'))
try {
  const page = await browser.newPage({ serviceWorkers: 'block' })
  const unexpected = []
  await page.route('**/*', route => {
    const req = route.request()
    const url = new URL(req.url())
    const name = url.pathname.slice(1) || 'index.html'
    if (req.method() !== 'GET' || url.origin !== 'https://localhost' || url.search || !allowed.has(name)) {
      unexpected.push(name)
      return route.abort()
    }
    return route.fulfill({ path: resolve('dist', name) })
  })
  page.on('pageerror', error => { throw error })
  await page.addInitScript(() => {
    window.showDirectoryPicker = async ({ mode }) => {
      if (mode !== 'readwrite') throw Error('Expected readwrite')
      const root = await navigator.storage.getDirectory()
      const card = await root.getDirectoryHandle(window.testCard, { create: true })
      await card.getDirectoryHandle('DCIM', { create: true })
      return card
    }
  })
  await page.goto('https://localhost/')
  assert.equal(await page.locator('input[name=mode]:checked').inputValue(), 'M')
  assert.equal(await page.locator('#afMode').innerText(), 'M')
  await page.locator('#theme').click()
  await page.reload()
  assert.equal(await page.locator('html').getAttribute('data-theme'), 'dark')
  assert.equal(await page.locator('#theme').getAttribute('aria-pressed'), 'true')
  await page.locator('#theme').click()
  assert.equal(await page.locator('html').getAttribute('data-theme'), 'light')
  const chooser = page.waitForEvent('filechooser')
  await page.locator('#source').click()
  await (await chooser).setFiles(resolve(source))
  await page.waitForFunction(() => document.querySelector('#source.ready') ||
    document.querySelector('#status').textContent, null, { timeout: 120000 })
  assert.ok(await page.locator('#source.ready').count(), await page.locator('#status').innerText())
  for (const mode of ['M', 'B']) {
    await page.evaluate(mode => { window.testCard = mode }, mode)
    if (mode === 'B') {
      await page.locator('#enable').click()
      await page.locator('.modes label').first().click()
      await page.locator('#lang').click()
    }
    assert.ok(await page.locator('#install').isDisabled())
    assert.ok(await page.locator('#success').isHidden())
    await page.locator('#confirm').check()
    await page.locator('#install').click()
    await page.waitForFunction(() => document.querySelector('#status').textContent)
    assert.ok(await page.locator('#success').isVisible(), await page.locator('#status').innerText())
    assert.ok(await page.locator('#bootTitle:focus').count())
    const firstUse = await page.locator('#enable').isChecked()
    for (const selector of ['#menuKey', '#first', '#binCheck', '#bootWarning']) {
      assert.equal(await page.locator(selector).isVisible(), firstUse)
    }
    assert.equal(await page.locator('.boot-steps li:visible').count(), firstUse ? 3 : 2)
    assert.match(await page.locator('#bootTitle').innerText(), firstUse ? /MENU 버튼을 누른 채/ : /without pressing MENU/)
    await page.locator('#lang').click()
    assert.match(await page.locator('#bootTitle').innerText(), firstUse ? /Hold MENU/ : /MENU를 누르지 말고/)
    await page.locator('#lang').click()
    const got = await page.evaluate(async () => {
      const result = {}
      async function walk(dir, path = '') {
        for await (const child of dir.values()) {
          if (child.kind === 'directory') await walk(child, path + child.name + '/')
          else {
            const hash = await crypto.subtle.digest('SHA-256', await (await child.getFile()).arrayBuffer())
            result[path + child.name] = Array.from(new Uint8Array(hash), x => x.toString(16).padStart(2, '0')).join('')
          }
        }
      }
      await walk(await (await navigator.storage.getDirectory()).getDirectoryHandle(window.testCard))
      return result
    })
    const want = { ...ref.payload, ...(mode === 'M' ? ref.grkit_files : {}) }
    want['GRKIT/STATE.TXT'] = createHash('sha256').update('55959817\r\n' + (mode === 'B' ? 3 : 4) + '\r\n').digest('hex')
    assert.deepEqual(got, want)
    await page.locator('#another').click()
    assert.ok(await page.locator('#success').isHidden())
    await page.locator('#confirm').check()
    await page.locator('#install').click()
    await page.waitForFunction(() => document.querySelector('#status').textContent)
    assert.match(await page.locator('#status').innerText(), /기존 설치|Existing setup/)
    assert.ok(await page.locator('#success').isHidden())
    console.log(mode, Object.keys(got).length, 'verified, reinstall blocked')
  }
  assert.deepEqual(unexpected, [])
} finally {
  await browser.close()
}
