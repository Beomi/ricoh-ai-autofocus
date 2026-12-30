# Ricoh AI Autofocus

**일반 RICOH GR IV (공식 펌웨어 1.21)용 실험용 SD 카드 AI 인물 추적 프로젝트**

[English README](README.md) · [기술 상세 (Technical Details)](TECHNICAL_DETAILS.md) · [상세 설치·복구 안내](docs/INSTALL.ko.md) · [모델과 측정 결과](docs/MODEL.md) · [출처 및 라이선스](NOTICE.md)

---

## 어떤 기능인가요?

Ricoh AI Autofocus는 **본체 펌웨어를 건드리지 않고** SD 카드만으로 **일반 RICOH GR IV (공식 펌웨어 1.21)**에 실시간 AI 인물 추적을 추가해 주는 실험용 프로젝트입니다.

반셔터를 누르기 전부터 화면 속 인물을 따라가며 현재 가장 확실하게 잡히는 대상을 **눈 → 얼굴 → 몸통** 순으로 표시해 줍니다.

- **`B` 모드 (`비동기 표시` — 화면 표시만):** 화면에 추적 네모만 보여 주고 초점은 건드리지 않습니다. 처음 시험해 볼 때 가장 안전합니다.
- **`M` 모드 (`비동기 AF` — 화면 표시 + 반셔터 AF):** 반셔터를 누르면 추적한 위치를 카메라의 **자동 영역 AF**에 전달합니다. 확실한 인물이 없으면 카메라가 평소처럼 일반 AF로 자연스럽게 돌아갑니다.

> [!WARNING]
> **시작하기 전에 꼭 확인하세요**
> - **일반 RICOH GR IV · 공식 펌웨어 `1.21` 전용입니다.** GR IV HDF, Monochrome 및 다른 펌웨어 버전에는 절대 사용하지 마세요.
> - **시험판 안내:** 로컬 빌드, 모의 측거, 카드 파일 대조까지 마친 실험판이며, 실제 촬영에서의 합초율·발열·장시간 안정성은 아직 검증 전입니다. 사람이 없는 배경에도 네모가 뜰 수 있고 `M` 모드에서는 그 위치에 초점을 잡으려 할 수 있습니다. 중요한 촬영 전에는 반드시 **여분 SD 카드**에서 **`B` 모드(표시만)**로 먼저 확인하세요.
> - **SD 스크립트 활성화 설정:** 이 설치는 본체 펌웨어를 덮어쓰지 않고 전원을 켤 때 SD에서 RAM으로 불러와 실행합니다. 다만 SD 스크립트를 처음 활성화하면 **그 설정은 카드를 빼도 본체에 유지**됩니다. (나중에 GRKit 삭제 절차로 언제든 끌 수 있습니다.)
> - **내 컴퓨터에서 빌드하는 이유:** [Ricoh 이용 조건](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html)과 [GRKit 라이선스 고지](https://raw.githubusercontent.com/ahonn/GRKit/v1.8.2/resources/LICENSES.md)에 따라 이 저장소에는 펌웨어, 완성된 카메라 실행 파일, SD ZIP을 올리지 않습니다. 대신 도구가 사용자가 적법하게 보유한 공식 `1.21` 파일을 **컴퓨터에서만 읽기 전용으로** 확인해 전용 패키지를 안전하게 만들어 줍니다. 일반 GRKit 카드에 `TENAF.GRM`이나 모델 가중치 파일(`.npz`)만 복사하면 동작하지 않으며, 기존 GRKit 모듈·레시피와 함께 사용하지 않습니다.
> - 진행 전에 [Ricoh 이용 조건](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html), [GRKit 사용 조건](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/TERMS.md), [GRKit 복구 가이드](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/RECOVERY.ko.md)를 먼저 확인해 주세요.

---

## PC용 크롬에서 바로 설치

[**SD 카드 설치 페이지 열기**](https://beomi.github.io/ricoh-ai-autofocus/) · [웹 빌드 구조와 재현 방법](web/README.md)

1. 컴퓨터에 보관한 공식 GR IV **1.21** ZIP 또는 `fwdc248b.bin`을 선택하세요. 크롬이 WebAssembly로 설치 파일을 만듭니다. 기존 `out/SD_ROOT` 폴더나 검증된 AI Autofocus 전용 ZIP도 사용할 수 있습니다.
2. 웹 기본값은 **M(반셔터 AF)**입니다. 초점을 바꾸지 않고 표시만 시험하려면 **B**를 선택하세요. 본체에 SD 스크립트를 처음 활성화할 때만 ‘이 카메라에서 처음 사용’을 켜세요. 카메라에서 사용한 여분 exFAT 카드를 백업하고 32 MB 이상 여유 공간을 확보하세요.
3. **SD 카드 선택 후 설치**를 누르고 `DCIM`이 보이는 카드 최상위 폴더에 쓰기를 허용하세요. 재검증 완료 후 운영체제에서 안전하게 꺼내고 아래 4단계를 따르세요.

크롬은 물리 장치·여유 공간·포맷을 확인하거나 카드를 다시 마운트하고 꺼낼 수 없습니다. 기존 설치 또는 최상위 `.bin`이 있으면 중단합니다. 기존 설치 백업·교체와 복구는 아래 Mac 도구를 이용하세요.

## Mac 명령줄 도구 준비물

1. 공식 펌웨어 **1.21**이 설치된 **일반 RICOH GR IV**와 **충전된 배터리**
2. 카메라에서 사용 가능한 **여분 exFAT SD 카드** (중요한 사진과 기존 설정은 미리 백업하세요. 이 도구는 카드를 포맷하지 않습니다) 및 SD 카드 리더
3. **Mac** (카드 직접 쓰기와 안전 검증 도구는 macOS용이며 Apple Silicon에서 확인했습니다)
4. [Ricoh 공식 다운로드 페이지](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html)에서 사용 조건에 동의해 받은 **공식 GR IV `1.21` 펌웨어** (ZIP 또는 내부 `fwdc248b.bin`) — 반드시 **Mac에만 보관하고 SD 카드에는 넣지 마세요**
5. Mac용 무료 도구(최초 1회 설치): Xcode 명령줄 도구, [Python 3.11 이상](https://www.python.org/downloads/macos/), [Rust (`rustup`)](https://rustup.rs/)

---

## 차근차근 따라하기

### 1단계: Mac 환경 준비 (처음 한 번만)

터미널에서 `git --version`이나 `clang --version`이 실행되지 않으면 먼저 `xcode-select --install`을 실행하세요. Python과 `rustup`이 준비되었다면 아래 명령을 순서대로 입력합니다.

```sh
git clone https://github.com/Beomi/ricoh-ai-autofocus.git
cd ricoh-ai-autofocus
rustup toolchain install 1.99.0 --profile minimal
python3 -m venv .venv
.venv/bin/python -m pip install ziglang==0.14.1
```

> [!TIP]
> 본인이 보유한 AI Autofocus 전용 패키지 ZIP 파일이 이미 있다면 컴파일러 설치 없이 `python3`만으로 바로 준비할 수 있습니다. 자세한 방법은 [상세 설치 안내](docs/INSTALL.ko.md#이미-전용-패키지-zip이-있는-경우)를 참고하세요.

---

### 2단계: Mac에서 SD 카드용 파일 만들기

이 단계는 Mac의 `out/SD_ROOT` 폴더에 설치 파일을 만들고 검증만 합니다. **아직 SD 카드에는 아무것도 쓰지 않습니다.**

아래 명령의 `$HOME/Downloads/fwdc248b.bin`은 실제로 내려받은 `1.21` 파일(`.bin` 또는 공식 `.zip`) 경로에 맞게 바꿔 주세요.

#### 경우 A: 이 카메라에서 GRKit / AI Autofocus를 처음 사용하는 경우

본체의 SD 스크립트를 켜기 위한 활성화 파일을 포함하고, 먼저 안전하게 화면 표시만 보는 **`B` 모드**로 준비합니다.

```sh
.venv/bin/python tenaf.py prepare \
  --firmware "$HOME/Downloads/fwdc248b.bin" \
  --enable-scripts --mode B
.venv/bin/python tenaf.py check
```

#### 경우 B: 이미 SD 스크립트가 활성화된 카메라 (또는 두 번째 카드를 만들 때)

`--enable-scripts` 없이 실행합니다. 처음 확인은 `--mode B`(표시만), 바로 AF까지 쓰려면 `--mode M`을 선택하세요.

```sh
.venv/bin/python tenaf.py prepare \
  --firmware "$HOME/Downloads/fwdc248b.bin" \
  --mode B
.venv/bin/python tenaf.py check
```

*(나중에 다른 모드로 하나 더 만들고 싶다면 `prepare`, `check`, `install` 명령에 `--out out-m`처럼 새 폴더 이름을 함께 지정하면 됩니다.)*

---

### 3단계: SD 카드에 안전하게 쓰기

1. SD 카드를 리더에 꽂고 **Finder**에서 카드 이름을 확인하세요 (예: `Untitled` → `/Volumes/Untitled`).
2. 아래 명령의 `Untitled`를 실제 카드 이름으로 바꾼 뒤, 먼저 **미리보기 명령**을 실행합니다 (카드에 아무것도 쓰지 않고 확인만 합니다).

```sh
.venv/bin/python tenaf.py install --card "/Volumes/Untitled"
```

3. 화면에 표시된 카드 이름, 용량, 모드, 활성화 여부가 맞는지 확인한 뒤 `--apply`를 붙여 실제로 기록합니다.

```sh
.venv/bin/python tenaf.py install --card "/Volumes/Untitled" --apply
```

설치 도구가 자동으로 챙겨 주는 안전장치:
- 사진 폴더(`DCIM/`)는 전혀 건드리지 않습니다.
- 카드에 기존 GRKit이나 시작 스크립트가 있으면 덮어쓰지 않고 **안전하게 중단**합니다. 기존 구성을 백업하고 교체하려면 `--replace --apply`를 사용하세요. 기존 파일은 Mac의 `~/TENAF-backups/`와 카드 안의 `AF13B001/BEFORE` 같은 폴더에 이중 백업됩니다. **화면에 출력된 백업 ID(예: `AF13B001`)를 꼭 메모해 두세요.**
- 쓰기가 끝나면 카드를 **읽기 전용으로 다시 마운트**해 모든 파일을 대조한 뒤 **자동으로 안전 추출**합니다. **완료 메시지가 나오기 전에는 카드를 빼지 마세요.**

---

### 4단계: 카메라 전원 켜기

#### 처음 활성화하는 경우 (`--enable-scripts` 사용) — *카메라당 딱 한 번만*

1. **SD 카드 최상위 폴더에 펌웨어 `.bin` 파일이 없는지 다시 한번 확인하세요.** *(내부 `SCRIPT/GRKIT/` 폴더 안의 `.BIN` 파일은 실행에 필요하므로 그대로 두세요.)*
2. 카메라 전원이 **꺼진 상태**에서 SD 카드를 넣습니다.
3. **`MENU` 버튼을 누른 채로 전원 버튼**을 눌러 켭니다.
4. 화면에 **Mode Set Command → Script Enable → Complete**가 표시되고 카메라가 스스로 꺼질 때까지 기다립니다.
5. 다음 부팅부터는 **`MENU`를 누르지 말고 평소처럼** 전원을 켜세요. *(활성화가 끝난 뒤에는 카드 최상위의 `00078560.636`, `DEVELOP.MOD` 두 파일은 지워도 됩니다. `SCRIPT/`와 `GRKIT/` 폴더는 남겨 두세요.)*

> [!CAUTION]
> 만약 펌웨어 업데이트 확인 화면이 뜨면 **절대 승인하지 마세요.** 이미 공식 펌웨어 업데이트가 시작되었다면 전원과 배터리를 건드리지 말고 Ricoh 공식 안내를 따르세요.

#### 이미 활성화된 카메라 (및 활성화 이후 평소 부팅)

1. SD 카드를 넣고 **`MENU` 없이 평소처럼** 전원을 켭니다.
2. 전원이 켜진 직후에는 로딩이 끝날 때까지 잠시 기다려 주세요 (첫 부팅은 평소보다 조금 더 걸립니다).

---

### 5단계: 카메라 설정 및 사용 방법

카메라를 아래 설정에 맞춰 주세요.
- **초점 모드:** `자동 영역 AF`
- **얼굴/눈 검출:** `자동 영역 AF만`
- **화면비 · 화각:** `3:2` 및 `28 mm` (크롭 없음)

#### 카메라에서 모드 바꾸기

GRKit 메뉴 → **TENAF**에서 언제든 모드를 바꿀 수 있습니다.
- **`비동기 표시` (`B`)** — 화면 표시만 합니다. 가로·양쪽 세로·옆모습·빈 배경에서 먼저 동작을 확인해 보세요.
- **`비동기 AF` (`M`)** — 화면 표시 + 반셔터 측거를 적용합니다.

#### 화면 표시 읽는 법

| 화면 표시 | 의미 |
|---|---|
| **청록색 네모** | 눈 *(최우선 대상)* |
| **노란색 네모** | 얼굴 |
| **보라색 네모** | 몸통 |
| **녹색 막대** *(`M` 모드 반셔터 시)* | 표시 위치와 카메라 측거 중심이 일치함 *(실제 초점은 확대 재생으로 확인하세요)* |

- **`M` 모드**에서 반셔터를 누르면 직전의 유효한 위치로 고정합니다. 사람 없는 배경에 네모가 잘못 떴다면 반셔터를 풀고 다시 잡아 주세요.
- 사용 중 평소보다 발열이나 지연이 심하게 느껴지면 전원을 끄고 사용을 중지하세요.

---

## 상황별 명령어 한눈에 보기

| 목적 | 실행할 명령 |
|---|---|
| 이 카메라에서 처음 사용 *(안전하게 표시만)* | `prepare ... --enable-scripts --mode B` |
| 이미 활성화됨 — 표시만 먼저 테스트 | `prepare ... --mode B` |
| 이미 활성화됨 — 반셔터 AF 바로 사용 | `prepare ... --mode M` |
| 기존 GRKit 카드 백업 후 교체 | `install --card "/Volumes/..." --replace --apply` |
| 교체한 카드를 원래대로 복원 | `restore --card "/Volumes/..." --backup AF13B001 --apply` |

---

## 되돌리기 및 문제 해결

- **잠시 AI Autofocus 없이 촬영하고 싶을 때:** GRKit 메뉴에서 **TENAF → 꺼짐**으로 바꾸거나, 일반 SD 카드로 교체하면 바로 순정 상태로 사용할 수 있습니다.
- **교체한 SD 카드를 이전 상태로 되돌릴 때:** 설치 시 메모한 백업 ID(예: `AF13B001`)로 먼저 미리보기를 확인한 뒤 복원합니다.

  ```sh
  .venv/bin/python tenaf.py restore --card "/Volumes/Untitled" --backup AF13B001
  .venv/bin/python tenaf.py restore --card "/Volumes/Untitled" --backup AF13B001 --apply
  ```

- **카메라가 정상 부팅되지 않을 때:** 먼저 공식 펌웨어 업데이트가 진행 중이 아닌지 확인하세요. 카메라가 완전히 꺼진 뒤 SD 카드를 빼고 카드 없이 전원을 켜 보세요. 렌즈를 억지로 밀거나 당기지 마세요. 자세한 절차는 [GRKit 복구 안내](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/RECOVERY.ko.md)를 따릅니다.
- **본체의 SD 스크립트 활성화 설정까지 끄고 싶을 때:** [GRKit의 SD 스크립트 끄기 안내](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/INSTALLATION-GR4.ko.md#grkit-삭제)를 참고하세요. (설정을 끄는 카드에도 최상위에 펌웨어 `.bin` 파일이 없어야 합니다.)

---

## 더 알아보기 및 라이선스

- **[TECHNICAL_DETAILS.md](TECHNICAL_DETAILS.md)** — 실행 아키텍처, GRKit 훅 구조, 4단계 신경망 파이프라인, 벤치마크 요약, 빌드 해시 검증, 회귀 테스트
- **[docs/INSTALL.ko.md](docs/INSTALL.ko.md)** ([English](docs/INSTALL.en.md)) — 오프라인·고정 버전 빌드, 기존 패키지 ZIP 사용, 수동 복사, 상세 복구 안내
- **[docs/MODEL.md](docs/MODEL.md)** — 모델 동작, 평가 결과 및 한계
- **[NOTICE.md](NOTICE.md)** · **[LICENSE](LICENSE)** — **GNU AGPL v3만 적용**

*RICOH IMAGING 및 GRKit 원저자와 독립적으로 개발한 프로젝트입니다. 공식 배포판이나 공식 지원 제품이 아닙니다.*
