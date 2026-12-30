# GR IV 1.21에 AI Autofocus 설치하기

PC용 크롬에서는 [웹 설치 프로그램](https://beomi.github.io/ricoh-ai-autofocus/)에서 공식 1.21 ZIP 또는 BIN을 선택해 바로 빌드하고 설치할 수 있습니다. [웹 사용법](../README.ko.md#pc용-크롬에서-바로-설치)을 참고하세요. 아래 명령어는 Mac용입니다.

[한국어 README](../README.ko.md) · [English README](../README.md) · [English Setup](INSTALL.en.md) · [기술 상세](../TECHNICAL_DETAILS.md) · [측정 결과](MODEL.md) · [복구](#정상-부팅이-되지-않을-때)

일반 GR IV의 **공식 펌웨어 1.21**만 대상으로 합니다. GR IV HDF, Monochrome, 다른 버전에는 적용하지 마세요. 원본 [GRKit v1.8.2 지원표](https://github.com/ahonn/GRKit/blob/v1.8.2/README.ko.md)는 1.21을 지원 목록에 넣었지만 실기 확인란에는 1.11과 1.20만 적었습니다. 같은 버전의 [설치 문서](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/INSTALLATION-GR4.ko.md) 첫 줄도 1.11이라고 적혀 있습니다. 여기서 사용하는 공식 GR IV ZIP의 릴리스 명세와 서명 검증 결과에는 1.21이 포함됩니다. AI Autofocus는 별도 실험판입니다.

> [!CAUTION]
> 중요한 사진과 기존 카드 내용을 컴퓨터에 먼저 백업하세요. 별도 카드를 권합니다. 본체 업데이트 메뉴, 빠른 시작용 펌웨어와 플래싱 도구를 사용하지 않습니다. SD 스크립트 활성화 설정은 본체에 남습니다. 오류가 나면 부팅이 멈출 수 있습니다. [GRKit 조건](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/TERMS.md), [복구 방법](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/RECOVERY.ko.md), [Ricoh 공식 소프트웨어 사용 조건](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html)을 먼저 확인하세요. Ricoh 파일은 복제·수정·역공학·양도에 제한이 있습니다. 이 프로젝트의 소스 공개가 Ricoh 파일 사용 권한을 부여하지 않습니다.

## 준비물

- 일반 GR IV 1.21 본체, 충전한 배터리, SD 리더, 카메라에서 사용 가능한 exFAT SD 카드. 도구는 카드를 포맷하지 않습니다.
- 직접 카드 쓰기 도구는 macOS용입니다. Apple Silicon에서 Python 3.11 이상, Git, curl, Xcode 명령줄 도구의 Apple Clang 21.0.0, Rust 1.99.0, ziglang 0.14.1의 LLD 19.1.7로 확인했습니다. 다른 컴파일러는 출력 해시가 달라 설치가 중단될 수 있습니다.
- 소스 빌드에는 [공식 다운로드 페이지](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html)에서 사용 조건에 동의하고 사용 권한을 확보한 **1.21**의 ZIP 또는 내부 `fwdc248b.bin`이 필요합니다. 카메라가 이미 1.21이어도 빌드용 입력은 필요합니다. 최신 Ricoh 버전이 1.21보다 높으면 다른 파일을 대신 쓸 수 없습니다. 컴퓨터에만 두세요.

### Mac 환경 준비

`git --version`이나 `clang --version`이 동작하지 않으면 `xcode-select --install`로 명령줄 도구를 설치합니다. [Python](https://www.python.org/downloads/macos/)과 [rustup](https://rustup.rs/)도 준비합니다. 한 번만 실행합니다.

```sh
git clone https://github.com/Beomi/ricoh-ai-autofocus.git
cd ricoh-ai-autofocus
rustup toolchain install 1.99.0 --profile minimal
python3 -m venv .venv
.venv/bin/python -m pip install ziglang==0.14.1
```

## 처음 활성화하는 경우

다른 카드에서 GRKit 또는 AI Autofocus를 이미 사용했고 SD 스크립트를 끈 적이 없다면 [활성화된 카메라](#이미-활성화된-카메라)로 이동하세요. 활성화는 본체별로 한 번 합니다.

1. 내려받은 1.21 파일 경로를 지정하고 **컴퓨터에서** 아래 명령을 실행하세요. 파일 이름이 다르면 실제 경로로 바꿉니다. 아래는 표시 전용 B입니다.

   ```sh
   .venv/bin/python tenaf.py prepare \
     --firmware "$HOME/Downloads/fwdc248b.bin" \
     --enable-scripts --mode B
   .venv/bin/python tenaf.py check
   ```

2. [카드에 쓰기](#카드에-쓰기)에 따라 설치합니다. 활성화 패키지에는 `SCRIPT/`, `GRKIT/`과 공식 GRKit에서 가져온 `00078560.636`, `DEVELOP.MOD`가 카드 최상위에 있습니다. 총 15개 파일입니다.
3. **카드 최상위에 .bin 파일이 없는지 확인하세요.** 펌웨어 파일이 있으면 MENU 부팅이 업데이트를 시작할 수 있습니다. `SCRIPT/GRKIT/` 안의 실행용 BIN은 필요한 파일이므로 그대로 두세요.
4. 카메라 전원이 꺼진 상태에서 카드를 넣습니다. **MENU 버튼을 누른 상태에서 전원을 켭니다.** Mode Set Command에서 Script Enable과 Complete가 표시되고 카메라가 스스로 꺼질 때까지 기다립니다.
5. 다음 부팅부터 **MENU를 누르지 않고** 평소처럼 전원을 켭니다. 활성화가 끝난 뒤에는 카드 최상위의 위 두 활성화 파일을 제거할 수 있습니다. `SCRIPT`와 `GRKIT`은 남겨 두세요.

업데이트 확인 화면이 뜨면 승인하지 마세요. 이미 공식 펌웨어 업데이트가 진행 중이면 전원과 배터리를 건드리지 말고 Ricoh의 지시를 따르세요.

## 이미 활성화된 카메라

첫 활성화용 파일이 필요 없습니다. 두 번째 카드를 만들 때도 이 방법을 사용합니다. 테스트 카드와 같은 **M**으로 시작하려면 다음 명령을 사용합니다. 표시만 보려면 `--mode B`로 바꿉니다.

```sh
.venv/bin/python tenaf.py prepare --firmware "$HOME/Downloads/fwdc248b.bin" --mode M
.venv/bin/python tenaf.py check
```

카드에 쓴 후 **MENU를 누르지 말고** 평소처럼 부팅합니다. 최상위에 `SCRIPT/`와 `GRKIT/`만 추가되며 실행에 필요한 파일은 13개입니다. 기존 테스트 카드에서 저장된 개인별 설정은 복사하지 않습니다.

## 이미 전용 패키지 ZIP이 있는 경우

본인이 보유한 AI Autofocus 전용 패키지 ZIP 파일을 사용합니다. 이 경로는 Python 표준 라이브러리만 사용하고 컴파일러나 Ricoh 파일을 요구하지 않습니다. GitHub 소스 ZIP이나 원본 GRKit ZIP과는 다른 파일입니다. 완성 ZIP은 이 저장소에 배포하지 않습니다.

```sh
python3 tenaf.py prepare --package "$HOME/Downloads/ai-autofocus-gr4-121.zip" --mode M
python3 tenaf.py check
```

처음 활성화한다면 `prepare`에 `--enable-scripts`를 추가해 공식 GRKit에서 두 설정 파일을 받으세요. 이후에는 [최초 활성화](#처음-활성화하는-경우) 2단계부터 따릅니다. 이 경로에서는 아래의 `.venv/bin/python`을 `python3`로 바꿔도 됩니다.

## 카드에 쓰기

`prepare`의 기본 출력은 현재 작업 폴더의 `out/`입니다. 기존 출력은 덮어쓰지 않습니다. 다른 구성을 준비하려면 새 경로를 `--out out-m`처럼 지정하고 `check`, `install`, `verify`에도 같은 옵션을 붙입니다.

1. SD 카드를 리더에 넣고 Finder에서 볼륨 이름을 확인하세요. 아래 `Untitled`를 실제 이름으로 바꾸고, 인쇄된 용량과 경로를 대조합니다.
2. 첫 명령은 조회만 합니다. 두 번째 명령이 실제 카드에 씁니다.

   ```sh
   .venv/bin/python tenaf.py install --card "/Volumes/Untitled"
   .venv/bin/python tenaf.py install --card "/Volumes/Untitled" --apply
   ```

3. 설치기는 기존 구성과 충돌하면 중단합니다. 기존 구성을 보존하며 교체하려면 다음 절을 사용하세요. 성공하면 읽기 전용 재마운트와 내용 대조 후 자동 추출합니다. **성공 메시지가 나오기 전에는 카드를 빼지 마세요.**
4. 직접 복사한다면 별도 빈 카드에 `out/SD_ROOT` **안의 내용**을 최상위로 복사합니다. `out`, `SD_ROOT`, `manifest.json`을 통째로 복사하지 않습니다. 직접 복사한 경우 첫 카메라 부팅 전에 `.venv/bin/python tenaf.py verify --card "/Volumes/Untitled"`로 대조하고 Finder에서 안전하게 추출하세요. 카메라가 실행되면 초기 표시 파일과 상태가 바뀌므로 이 검사는 첫 부팅 전 전용입니다.

### 카드에 들어가는 항목

```text
SD 카드 최상위
├── SCRIPT/
│   ├── STARTUP.TTL
│   └── GRKIT/
│       ├── CORE.BIN
│       ├── MODULES/TENAF.GRM
│       └── 나머지 검증된 실행 파일
├── GRKIT/STATE.TXT
├── 00078560.636     최초 활성화 시에만 추가
└── DEVELOP.MOD      최초 활성화 시에만 추가
```

가중치는 빌드할 때 정수 배열로 실행부에 포함됩니다. 위 구조는 설명용입니다. 필요한 파일을 골라 복사하지 말고 설치 도구 또는 준비된 폴더 전체를 사용하세요.

## 기존 카드 교체와 복원

기존 GRKit 설정, 레시피, 다른 시작 스크립트를 함께 실행하거나 병합하지 않습니다. 아래 명령은 기존 `SCRIPT`, `GRKIT`, 두 활성화 파일과 관련 macOS 메타데이터를 백업하고 교체합니다. DCIM은 설치 대상에서 제외합니다.

```sh
.venv/bin/python tenaf.py install --card "/Volumes/Untitled" --replace --apply
```

이전 구성이 있으면 Mac의 `~/TENAF-backups/`에 ZIP을 저장합니다. 카드에는 `AF13B001/BEFORE`처럼 사용하지 않은 이름을 골라 원래 구성을 보관합니다. 인쇄된 이름을 적어 두세요. 이전 설치가 없었다면 빈 원래 상태로 되돌릴 수 있습니다. 복원 역시 먼저 미리보기로 확인합니다.

```sh
.venv/bin/python tenaf.py restore --card "/Volumes/Untitled" --backup AF13B001
.venv/bin/python tenaf.py restore --card "/Volumes/Untitled" --backup AF13B001 --apply
```

복원은 같은 카드의 변경 없는 백업을 사용합니다. 현재 설정도 새 백업으로 보존합니다. 도중에 전원이 끊겼거나 검사에 실패했다면 카메라에 넣지 말고 컴퓨터에서 백업부터 확인하세요. 수동 복사나 다른 설치기로 만든 백업은 이 명령의 대상이 아닙니다.

## 카메라에서 확인하기

- 자동 영역 AF, 얼굴/눈 검출 **자동 영역 AF만**, 3:2, 28 mm를 기준으로 합니다. 처음 시작하거나 교체한 직후에는 평소보다 오래 걸릴 수 있습니다. 표시가 뜰 때까지 기다리세요.
- GRKit의 TENAF 설정에서 `비동기 표시`는 B, `비동기 AF`는 M입니다. 가능한 경우 먼저 B로 가로·양쪽 세로, 옆모습, 빈 배경을 확인합니다. M으로 바꾼 다음 반셔터를 시험합니다.
- 청록은 눈, 노랑은 얼굴, 보라는 몸통입니다. M에서 반셔터를 누르면 직전의 유효한 위치를 고정합니다. 녹색 막대는 표시와 측거 중심이 맞았다는 뜻입니다. 실제 합초는 확대 재생으로 확인하세요.
- 사람이 없는 곳의 네모도 측거로 이어질 수 있습니다. 잘못된 위치를 잡으면 반셔터를 풀고 다시 잡으세요. 발열이나 지연이 심하면 전원을 끄고 사용을 중지하세요.

## 정상 부팅이 되지 않을 때

배터리와 전원을 다루기 전에 공식 업데이트 진행 여부를 확인하세요. 일반 SD 로딩에서 멈췄다면 [GRKit 복구 안내](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/RECOVERY.ko.md)를 따릅니다. 카메라가 완전히 꺼진 뒤 SD를 빼고 카드 없이 켭니다. 렌즈를 억지로 밀거나 당기지 마세요.

SD 스크립트 설정은 앱 제거와 별개입니다. 끄려면 [GRKit의 SD 스크립트 끄기 안내](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/INSTALLATION-GR4.ko.md#grkit-삭제)를 따릅니다. 설정을 끄는 카드도 최상위에 펌웨어 파일이 없어야 합니다.

## GRKit 다운로드와 버전 고정

소스 경로에서는 `prepare`가 최신 정식 버전과 테스트한 **v1.8.2**를 대조합니다. 공식 ZIP의 SHA-256, 공식 서명, 고정한 Git 커밋, 빌드 결과의 개별 파일 해시가 모두 맞아야 설치 폴더를 만듭니다. 새 버전이 나오거나 GitHub API 사용량 제한에 걸렸다면, 버전을 임의로 바꾸지 말고 검토 후 `--pinned`로 v1.8.2를 명시하세요. 수동 다운로드를 원하면 다음 파일을 사용합니다.

```sh
curl -fL --proto '=https' --proto-redir '=https' \
  https://github.com/ahonn/GRKit/releases/download/v1.8.2/GRKit-1.8.2-gr4.zip \
  -o "$HOME/Downloads/GRKit-1.8.2-gr4.zip"
.venv/bin/python tenaf.py prepare --mode M --out out-pinned \
  --grkit-zip "$HOME/Downloads/GRKit-1.8.2-gr4.zip" \
  --firmware "$HOME/Downloads/fwdc248b.bin"
```

빌드에 필요한 Cargo 캐시와 태그가 있는 원본 Git 저장소도 컴퓨터에 준비되어 있다면 `--source "/path/to/GRKit" --offline`을 추가할 수 있습니다. 네트워크를 통한 펌웨어 업로드는 수행하지 않습니다. 빌드 결과의 해시가 다르면 설치를 멈추고 컴파일러와 링크 도구 버전을 확인하세요.
