// SPDX-License-Identifier: AGPL-3.0-only
const $ = id => document.getElementById(id)
const supported = window.isSecureContext && 'showDirectoryPicker' in window && window === window.top
let english = new URLSearchParams(location.search).get('lang') === 'en'
let files = null
let busy = false
let writing = false
let installed = null
let sourceLabel = ''
let message = null
const t = (ko, en) => english ? en : ko
const mode = () => document.querySelector('input[name=mode]:checked').value

const messages = {
  missing: ['필수 파일이 없습니다. out/SD_ROOT 폴더를 선택하세요.', 'Missing a required file. Select out/SD_ROOT.'],
  invalid: ['설치 파일이 검증된 버전과 다릅니다. 설치를 중단했습니다.', 'File verification failed. Installation stopped.'],
  archive: ['검증된 AI Autofocus 전용 ZIP을 선택하세요. 소스 ZIP은 사용할 수 없습니다.', 'Select the verified AI Autofocus ZIP, not a source archive.'],
  badFirmware: ['일반 GR IV용 공식 1.21 ZIP 또는 fwdc248b.bin과 일치하지 않습니다.', 'Expected the official standard GR IV 1.21 ZIP or fwdc248b.bin.'],
  build: ['자동 빌드에 실패했습니다. 네트워크를 확인하고 다시 시도하거나 SD_ROOT 폴더를 선택하세요.', 'Build failed. Check the connection and retry, or select a prepared SD_ROOT.'],
  conflict: ['기존 설치 파일이 있어 쓰지 않았습니다. 다른 카드 또는 백업을 지원하는 Mac 설치 도구를 사용하세요.', 'Existing setup detected. Use a spare card or the Mac installer with backup.'],
  root: ['DCIM 폴더가 없습니다. 카메라에서 사용한 여분 SD 카드의 최상위 폴더를 선택하세요.', 'DCIM not found. Choose the root of a spare card initialized by your camera.'],
  firmware: ['카드 최상위에 .bin이 있습니다. 컴퓨터로 옮긴 후 다시 시도하세요. MENU로 부팅하지 마세요.', 'Remove the .bin from the card root before retrying. Do not boot with MENU.'],
  readback: ['기록한 파일의 내용이 다릅니다.', 'Read-back mismatch.'],
  rolledBack: ['설치를 중단하고 이번에 만든 파일을 정리했습니다. 쓰기 잠금·권한·여유 공간을 확인하세요.', 'Installation stopped. New files were removed. Check write protection, permissions and free space.'],
  partial: ['설치가 중단되어 일부 파일이 남았을 수 있습니다. 카메라에 넣지 마세요. 카드 내용을 확인하고 복구 안내를 참고하세요.', 'Installation incomplete. Some files may remain. Keep the card out of the camera and consult Recovery.'],
  denied: ['접근 권한이 없습니다. 크롬에서 폴더 접근을 허용하고 SD 카드의 잠금을 확인하세요.', 'Access denied. Allow folder access in Chrome and check the write lock.'],
  unavailable: ['파일에 접근할 수 없습니다. 연결과 권한을 확인한 뒤 다시 시도하세요.', 'Cannot access files. Check connection and permissions and retry.'],
  busy: ['다른 탭에서 설치 중입니다. 완료 후 다시 시도하세요.', 'An installation is running in another tab. Try again when it finishes.'],
}
function describe(error) {
  const key = error.codeName || (['NotAllowedError', 'SecurityError'].includes(error.name) ? 'denied' : 'unavailable')
  const label = t(...(messages[key] || messages.unavailable))
  const detail = error.detail || (error.cause ? describe(error.cause) : error.name === 'Error' ? '' : error.name)
  return [label, detail].filter(Boolean).join('\n')
}
function updateBootGuide() {
  $('success').hidden = $('another').hidden = !installed
  if (!installed) return
  const { firstUse } = installed
  for (const id of ['menuKey', 'first', 'binCheck', 'bootWarning']) $(id).hidden = !firstUse
  $('bootLabel').textContent = firstUse
    ? t('이 카메라에서 최초 1회', 'Once per camera')
    : t('이미 활성화된 카메라', 'SD scripts already enabled')
  $('bootTitle').textContent = firstUse
    ? t('MENU 버튼을 누른 채 전원을 켜세요', 'Hold MENU while powering on')
    : t('MENU를 누르지 말고 전원만 켜세요', 'Power on without pressing MENU')
  $('normalBoot').textContent = firstUse
    ? t('자동으로 꺼진 후 다시 켤 때부터는 MENU 없이 전원 버튼만 누르세요.', 'After automatic shutdown, press only the power button to restart. Use normal power-on from now on.')
    : t('이미 SD 스크립트가 켜져 있으므로 전원 버튼만 누르고 로딩을 기다리세요.', 'SD scripts are enabled. Press only the power button and wait for loading to finish.')
}

function update() {
  $('compat').hidden = supported
  $('controls').disabled = !supported || busy
  $('controls').hidden = Boolean(installed)
  updateBootGuide()
  $('install').disabled = !files || !$('confirm').checked || busy
  $('lang').disabled = busy
  $('activationTip').textContent = $('enable').checked
    ? t('활성화 파일 2개를 포함합니다. SD 스크립트 설정은 본체에 남습니다.', 'Includes two activation files. The SD script setting persists on the camera.')
    : t('SD 스크립트가 이미 켜진 본체용입니다. 활성화 파일을 제외합니다.', 'For cameras with SD scripts already enabled. Skips the two activation files.')
  $('source').classList.toggle('ready', !!files)
  $('sourceIcon').setAttribute('href', files ? '#check' : '#folder')
  $('sourceName').textContent = files ? sourceLabel : t('펌웨어 1.21 선택', 'Choose firmware 1.21')
  $('sourceInfo').textContent = files
    ? t('SHA-256 검증 완료', 'SHA-256 verified') + ' · ' + ($('enable').checked ? 15 : 13) + t('개 파일', ' files')
    : t('공식 ZIP이나 fwdc248b.bin을 끌어놓아도 됩니다.', 'Drop the official ZIP or fwdc248b.bin here')
  $('afMode').textContent = mode()
  $('modeTip').textContent = mode() === 'B'
    ? t('처음에는 초점을 바꾸지 않는 B 모드를 권장합니다.', 'Try B first. Tracking boxes appear without changing focus.')
    : t('반셔터를 누르면 추적한 위치에 초점을 맞춥니다. 오인식에 주의하세요.', 'Half-press to focus on the tracked target. False detections are possible.')
  $('progress').hidden = !busy
  $('status').classList.toggle('good', !!installed)
  $('status').textContent = installed
    ? t('설치 완료 · ', 'Installed · ') + installed.count + t('개 파일 재검증 완료', ' files verified') + ' · ' + installed.mode
    : message ? describe(message) : ''
}
function translate() {
  document.documentElement.lang = english ? 'en' : 'ko'
  for (const el of document.querySelectorAll('[data-en]')) {
    if (!el.dataset.ko) el.dataset.ko = el.innerHTML
    if (english) el.textContent = el.dataset.en
    else el.innerHTML = el.dataset.ko
  }
  for (const id of ['guide', 'recovery']) {
    $(id).href = $(id).href.replace(/(\.(?:ko|en))?\.md$/, english ? (id === 'guide' ? '.en.md' : '.md') : '.ko.md')
  }
  $('how').href = $('guide').href
  $('language').textContent = english ? '한국어' : 'EN'
  $('theme').setAttribute('aria-label', t('다크 모드', 'Dark mode'))
  update()
}
function progress(text, percent) {
  $('current').textContent = text
  $('progress').querySelector('progress').value = percent
}
async function task(action) {
  if (busy) return
  busy = true
  message = null
  progress(t('확인 중…', 'Checking…'), 1)
  update()
  try {
    await action()
  } catch (error) {
    if (error.name !== 'AbortError') {
      message = error
      $('confirm').checked = false
    }
  } finally {
    busy = false
    writing = false
    update()
    if (installed) {
      $('bootTitle').focus({ preventScroll: true })
      $('status').scrollIntoView({ block: 'start' })
    } else if (message) $('status').scrollIntoView({ block: 'nearest' })
  }
}
async function build(firmware) {
  const worker = new Worker('./worker.mjs', { type: 'module' })
  try {
    return await new Promise((resolve, reject) => {
      const error = () => reject(Object.assign(Error('build'), { codeName: 'build' }))
      worker.onerror = worker.onmessageerror = error
      worker.onmessage = ({ data }) => {
        if (data.error) error()
        else if (data.files) resolve(data.files)
        else progress(t('자동 빌드 중 · ', 'Building · ') + data.step + ' ' + data.percent + '%', data.percent)
      }
      worker.postMessage({ firmware, hashes: ref.assets, expected: ref.firmware_sha256 }, firmware ? [firmware] : [])
    })
  } finally {
    worker.terminate()
  }
}
async function prepare(input, type) {
  files = null
  $('confirm').checked = false
  update()
  let next
  if (type === 'firmware') next = await build(await firmwareInput(input, ref))
  else if (type === 'zip') next = await fromZip(input, ref)
  else if (type === 'local') next = input
  else next = await fromFolder(input, ref)
  await plan(next, ref, 'B', false)
  if (!next[activation[0]] && !next[activation[1]]) Object.assign(next, await build(null))
  await plan(next, ref, 'B', true)
  files = next
  sourceLabel = type === 'local' ? 'TENAF · GR IV 1.21' : input.name
}
function setTheme(dark) {
  document.documentElement.dataset.theme = dark ? 'dark' : 'light'
  $('theme').setAttribute('aria-pressed', String(dark))
  $('theme').querySelector('use').setAttribute('href', dark ? '#sun' : '#moon')
}
try { setTheme(localStorage.getItem('tenaf-theme') === 'dark') } catch { setTheme(false) }
$('theme').onclick = () => {
  setTheme(document.documentElement.dataset.theme !== 'dark')
  try { localStorage.setItem('tenaf-theme', document.documentElement.dataset.theme) } catch {}
}
$('help').onclick = () => $('instructions').showModal()
$('lang').onclick = () => { english = !english; translate() }
$('controls').onchange = event => {
  if (event.target !== $('file')) message = null
  update()
}
$('folderBtn').onclick = () => task(async () => {
  const input = await window.showDirectoryPicker({ id: 'tenaf-source', mode: 'read' })
  await prepare(input, 'folder')
})
function pick(type) {
  $('file').value = ''
  $('file').accept = type === 'zip' ? '.zip' : '.zip,.bin'
  $('file').onchange = () => {
    const input = $('file').files[0]
    if (input) task(() => prepare(input, type))
  }
  $('file').click()
}
$('source').onclick = () => pick('firmware')
$('zip').onclick = () => pick('zip')
$('source').ondragover = event => {
  event.preventDefault()
  if (!busy) $('source').classList.add('over')
}
$('source').ondragleave = () => $('source').classList.remove('over')
$('source').ondrop = event => {
  event.preventDefault()
  $('source').classList.remove('over')
  if (busy || !supported) return
  const item = event.dataTransfer.items[0]
  if (!item || item.kind !== 'file') return
  task(async () => {
    const entry = await item.getAsFileSystemHandle()
    if (entry.kind === 'directory') await prepare(entry, 'folder')
    else await prepare(await entry.getFile(), 'firmware')
  })
}
$('install').onclick = () => task(async () => {
  if (!files || !$('confirm').checked) return
  const root = await window.showDirectoryPicker({ id: 'tenaf-card', mode: 'readwrite' })
  await navigator.locks.request('tenaf-install', { ifAvailable: true }, async lock => {
    if (!lock) fail('busy')
    writing = true
    const firstUse = $('enable').checked
    const selectedMode = mode()
    const count = await install(root, files, ref, selectedMode, firstUse, (stage, path, done, total) => {
      const label = stage === 'writing' ? t('기록 중', 'Writing') : t('재검증 중', 'Verifying')
      progress(label + ' · ' + root.name + ' / ' + path, 100 * done / total)
    })
    installed = { count, firstUse, mode: selectedMode }
  })
})
$('another').onclick = () => {
  installed = null
  $('confirm').checked = false
  update()
  $('confirm').focus()
}
window.addEventListener('beforeunload', event => {
  if (writing) {
    event.preventDefault()
    event.returnValue = true
  }
})
translate()
if (localPackage) {
  document.querySelector('.alternatives').hidden = true
  $('licenses').hidden = true
  $('source').ondrop = $('source').ondragover = null
  $('source').disabled = true
  task(() => prepare(Object.fromEntries(Object.entries(localPackage).map(([path, value]) =>
    [path, Uint8Array.from(atob(value), char => char.charCodeAt(0))])), 'local'))
}
