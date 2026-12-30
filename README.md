# Ricoh AI Autofocus · TENAF SD 13

**일반 RICOH GR IV · 공식 펌웨어 1.21 · 실험용 SD 카드 프로젝트**

반셔터를 누르기 전부터 인물을 따라가며 눈, 얼굴, 몸통 중 현재 신뢰할 수 있는 영역을 표시합니다. **B**에서는 표시만 하고, **M**에서는 자동 영역 AF의 반셔터 측거에 선택한 위치를 전달합니다. 확인된 대상이 없으면 카메라의 일반 AF 경로로 돌아갑니다.

[한국어 설치·복구 안내](docs/INSTALL.ko.md) · [English setup](docs/INSTALL.en.md) · [모델과 측정 결과](docs/MODEL.md) · [소스 및 라이선스](NOTICE.md)

> [!WARNING]
> 현재 SD 13은 로컬 빌드·모의 측거·카드 파일 대조를 마친 시험판입니다. 실제 촬영에서의 합초율, 발열과 장시간 안정성은 검증 전입니다. 사람 없는 장면에서도 네모가 뜰 수 있고 M에서는 그 위치로 측거할 수 있습니다. 중요한 촬영 전에는 별도 카드에서 **B**로 먼저 확인하세요.

## 펌웨어와 SD 카드

이 설치 절차는 본체 펌웨어를 업데이트하지 않습니다. 전원을 켤 때 SD에서 코드를 불러와 작동 중인 카메라의 RAM에서 실행합니다. SD 스크립트를 처음 활성화하면 **그 설정은 카드를 빼도 유지**됩니다. 이 프로젝트에서는 빠른 시작용 펌웨어 설치를 사용하지 않습니다.

[GRKit v1.8.2](https://github.com/ahonn/GRKit/releases/tag/v1.8.2) 기반으로 실행부를 수정했습니다. 일반 GRKit에 `TENAF.GRM` 또는 `sd13.npz`만 복사하면 AF가 동작하지 않습니다. 아래 도구가 지원 버전을 확인하고, 검증된 정수 가중치를 실행부에 포함해 전용 패키지를 만듭니다. **기존 GRKit 모듈을 함께 사용하지 않습니다.** 생성하는 전용 패키지는 공식 GRKit 서명 배포판이 아닙니다.

[GRKit 라이선스 고지](https://raw.githubusercontent.com/ahonn/GRKit/v1.8.2/resources/LICENSES.md)에 따르면 실행부에는 펌웨어 확인용 Ricoh 데이터가 일부 들어갑니다. 따라서 공개 저장소에는 펌웨어, 완성된 실행 바이너리, SD ZIP을 싣지 않습니다. 소스 빌드에는 사용자가 적법하게 사용할 수 있는 공식 1.21 파일을 **컴퓨터에서만** 읽기 전용으로 사용합니다. [Ricoh의 이용 조건](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html)은 복제·수정·역공학·양도를 제한합니다. 적용되는 약관과 사용 권한을 먼저 확인하세요. [GRKit 사용 조건](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/TERMS.md)과 [복구 가이드](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/RECOVERY.ko.md)도 확인하세요.

## 빠른 시작

[환경 준비](docs/INSTALL.ko.md#준비물)를 마친 macOS 사용자용입니다. 아래는 **이미 SD 스크립트가 활성화된 카메라**에서 B로 시작합니다. 처음이라면 [최초 활성화 순서](docs/INSTALL.ko.md#처음-활성화하는-경우)를 먼저 읽으세요.

```sh
git clone https://github.com/Beomi/ricoh-ai-autofocus.git
cd ricoh-ai-autofocus
python3 -m venv .venv
.venv/bin/python -m pip install ziglang==0.14.1
.venv/bin/python tenaf.py prepare --firmware "$HOME/Downloads/fwdc248b.bin" --mode B
.venv/bin/python tenaf.py check
```

`prepare`는 GitHub 최신 정식 GRKit 릴리스와 고정된 지원 버전을 대조합니다. 공식 GR IV ZIP과 소스를 받아 서명과 해시를 검증하고 로컬 `out/SD_ROOT`를 만듭니다. 이 단계에서 SD에 쓰지 않습니다. [기존 SD 13 ZIP](docs/INSTALL.ko.md#이미-sd-13-zip이-있는-경우)이 있다면 소스 빌드를 생략할 수 있습니다.

SD를 리더에 꽂고 실제 볼륨 이름으로 바꾸세요. 첫 명령은 미리보기입니다. 기기와 용량을 확인한 뒤 두 번째 명령을 실행합니다.

```sh
.venv/bin/python tenaf.py install --card "/Volumes/Untitled"
.venv/bin/python tenaf.py install --card "/Volumes/Untitled" --apply
```

기존 시작 구성이 있으면 쓰기를 중단합니다. [백업 후 교체](docs/INSTALL.ko.md#기존-카드-교체와-복원)를 참고하세요. 정상 완료 시 읽기 전용으로 다시 마운트해 파일을 대조하고 카드를 추출합니다.

| 목적 | 선택 |
|---|---|
| 처음이거나 오검출 확인 | `--mode B` · 비동기 표시 |
| 반셔터에 표시 위치 적용 | `--mode M` · 비동기 AF |
| 본체의 SD 스크립트가 꺼져 있음 | `prepare`에 `--enable-scripts` 추가, 카드 루트에 펌웨어 `.bin`이 없어야 함 |
| 이미 활성화된 카메라, 두 번째 카드 | 활성화 옵션 없이 평소처럼 전원 켜기 |

카메라는 **자동 영역 AF**, 얼굴/눈 검출 **자동 영역 AF만**, 3:2와 28 mm에서 확인하세요. 전원이 켜진 직후에는 로딩을 기다립니다. 대기 탐색 5Hz, 추적 10Hz는 목표치입니다.

## 결과를 읽는 법

같은 장면에서 단독 탐색 결과를 비교했습니다. 아래 수치는 렌즈의 실제 합초율이 아닙니다.

| 조건 | SD 12 | SD 13 |
|---|---:|---:|
| 개인 평가 사진에서 대상 영역 일치 | 500 / 1,000 | 510 / 1,000 |
| Open Images 얼굴 적중 | 256 / 600 | 290 / 600 |
| 가려진 얼굴 적중 | 79 / 206 | 95 / 206 |
| 가까운 눈 적중 추정 | 411 / 1,212 | 525 / 1,212 |
| 사람 없음 검수 사진의 오검출 · 낮을수록 좋음 | 92 / 2,000 | 119 / 2,000 |

학습에는 개인 사진과 공개 자료를 사용했습니다. [가중치](weights/sd13.npz)에는 신경망 파라미터와 정규화 통계가 있습니다. 개인 사진, 개별 주석, 카메라별 상태 파일이나 백업은 공개하지 않습니다.

## 개발과 출처

- [GRKit에 적용하는 변경](src/grkit.patch), [AF 실행 소스](src/runtime), [TENAF 모듈](src/TENAF)
- [알려진 파일 해시](reference.json), [정수 가중치 재생성](tools/export_weights.py), [검증과 한계](docs/MODEL.md)
- [GNU AGPL v3만 적용](LICENSE) · [변경 및 권리 고지](NOTICE.md)

RICOH IMAGING 및 GRKit 원저자와 독립적으로 개발한 프로젝트입니다. 공식 배포판이나 공식 지원 제품이 아닙니다.
