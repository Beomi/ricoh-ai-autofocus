# Technical Details — Ricoh AI Autofocus (TENAF SD 13)

[English README](README.md) · [한국어 README](README.ko.md) · [Model & Benchmarks](docs/MODEL.md) · [Install (EN)](docs/INSTALL.en.md) · [설치 안내 (KO)](docs/INSTALL.ko.md) · [Notices & License](NOTICE.md)

This document covers the architecture, on-camera runtime design, neural network pipeline, reproducible build and verification flow, SD card safety mechanisms, benchmarks, and development tests for **TENAF SD 13** on the regular **RICOH GR IV (firmware 1.21)**.

For step-by-step end-user setup and camera usage instructions, see [README.md](README.md) ([한국어](README.ko.md)).

---

## 1. Target, Upstream Base, and Provenance

| Item | Verified Value |
|---|---|
| Target camera & firmware | Regular RICOH GR IV · Official firmware `1.21` (`gr4-1.21`) |
| Firmware input (`fwdc248b.bin`) | `38,917,288` bytes · SHA-256 `bf4d6c35f6da1c16ed5f2943af570eab8fef326f7501a2b3ce5413fa55ec5c99` |
| Upstream base | [GRKit v1.8.2](https://github.com/ahonn/GRKit/releases/tag/v1.8.2) · commit `f34203141ef80125922cd2d178f1340538736990` |
| Upstream GR IV archive | `GRKit-1.8.2-gr4.zip` · SHA-256 `b99ae1b6398f370e4665aa09ef424ba5c3f5bd322e35f0df1fe223e9d680e5b0` |
| Model weights archive | [`weights/sd13.npz`](weights/sd13.npz) · SHA-256 `c7f44641e2e64e1450dc6cf21e4e90436167f202a454412b15f98a687e9c49e4` |
| Verified `SCRIPT/` payload | 12 files · `2,077,035` bytes total (exact hashes in [`reference.json`](reference.json)) |
| License | [GNU AGPL v3 only](LICENSE) (see [NOTICE.md](NOTICE.md) for provenance and third-party terms) |

### Why a Local Custom Build Is Required

- **Custom runtime integration:** TENAF requires a modified GRKit core that exposes live-view luminance (Y-plane) sampling, an RTOS background job slot, and Auto-area AF metering handoff hooks for `gr4-1.21`. Copying `TENAF.GRM` or `weights/sd13.npz` onto a stock GRKit SD card will not activate AI autofocus.
- **No firmware or compiled core redistribution:** Per the [GRKit license notice](https://raw.githubusercontent.com/ahonn/GRKit/v1.8.2/resources/LICENSES.md), compiled cores embed small firmware-identification sequences. Accordingly, this public repository ships only source code, patches, tooling, and model weights—never Ricoh firmware, disassembly, reference instruction bytes for the new integration, GRKit release archives, activation files, compiled cores, or prebuilt SD card ZIPs.
- **Read-only local firmware binding:** The owner supplies their authorized local copy of official `1.21` (`fwdc248b.bin` or the official Ricoh ZIP) on their computer only. The build tool reads it locally to verify target compatibility and build the core; it never uploads the firmware or places it on the SD card.
- **No flashing:** The normal SD installation loads code into camera RAM at boot via GRKit's script loader (`SCRIPT/STARTUP.TTL`). Fast-boot firmware flashing is not used. First-time SD script activation toggles a persistent camera setting stored on the body even when the card is removed.

---

## 2. On-Camera Runtime Architecture

The runtime consists of upstream GRKit modifications in [`src/grkit.patch`](src/grkit.patch), the C/ARM inference and AF-routing runtime in [`src/runtime/`](src/runtime), and the GRKit UI module in [`src/TENAF/`](src/TENAF).

### 2.1 GRKit Patch and Target Hooks (`gr4-1.21` only)

[`src/grkit.patch`](src/grkit.patch) extends GRKit strictly for `gr4-1.21` (no hooks are attached to any other camera or firmware version):

- **8 firmware hook sites** bound at build time via [`tools/bind_121.rs`](tools/bind_121.rs) (which reads the 4-byte stock instruction words at the 8 known `gr4-1.21` addresses from the user's verified local `fwdc248b.bin` and validates exact SHA-256 hashes of `src/target/gr4_121.rs` before and after insertion):
  - **Face Detection (FD) service hooks:** `tenaf_detect` (`bl`), `tenaf_release` (`bl`), `tenaf_report` (`bl`)
  - **AF & metering routing hooks:** `tenaf_read` (`b`), `tenaf_plan` (`bl`), `tenaf_window` (`bl`), `tenaf_gate` (`bl`), `tenaf_select` (`bl`)
- **Static RAM reservation (zeroed at boot):**
  - `GRKIT_HOST_TENAF`: 30,720 bytes (`7,680` words) appended to the GRKit host header (`GRKIT_HOST_HEADER_SIZE`: `10,032` → `40,752` bytes) for `TenState`, scratch buffers, history, and telemetry counters.
  - `TA5_JOB_ADDRESS`: 64-byte-aligned 6,400-byte RTOS job block reserved inside GRKit's `SERVICES_SIZE` (with fastboot `CACHE_BYTES` adjusted from 1 MB to 640 KB).
- **Viewfinder & telemetry hooks:**
  - `viewfinder.h`: wires `ten_draw` (overlay rendering), `tn_redraw_due` (redraw coalescing and async slice stepping), `tn_deactivate` (viewfinder leave cleanup), and `t7_after` (repainting half-press registration marks after the native focus frame draws).
  - `loader.rs`: emits `tenaf1`, `tenaf6`, and `tenaf8` diagnostic counter lines into `PROFILE.LOG`.

### 2.2 Multi-Task Execution Model

All camera tasks run without file I/O and without blocking locks:

1. **FD Task ([`src/runtime/tenaf.h`](src/runtime/tenaf.h), [`src/runtime/client.h`](src/runtime/client.h))**
   - `tenaf_detect`, `tenaf_release`, and `tenaf_report` execute in sequence inside the native FD task while preserving native return values and native results.
   - Before the FD service unlocks, `tn_sample` / `tn_plane` cross-check descriptor bounds and RAM ranges, then copy the luminance (Y) pixels and native face-detector records into private buffers. No sensor or camera pointers escape into inference.
   - In asynchronous modes (`B` = Async view, `M` = Async AF), `t5_post` submits a job to the statically reserved RTOS job slot (`Ta5Job`) and `t5_collect` reclaims completed results using atomic state transitions (`TS_FREE → TS_WRITING → TS_READY → TS_RUNNING → TS_DONE / TS_CANCELLED / TS_ERROR`).
   - New inference pauses automatically while the shutter is half-pressed (`SHUTTER_HALF_PRESSED()`).

2. **App Task ([`src/runtime/tenaf.h`](src/runtime/tenaf.h), [`src/runtime/mark.h`](src/runtime/mark.h))**
   - `tn_redraw_due` runs on live-view updates and calls `t5_step` (`ta5_slice`) to execute inference in bounded MAC slices per update, keeping the UI responsive.
   - `ten_draw` validates live-view preconditions (720×480 uncropped `3:2` 28 mm canvas, supported focus mode, non-preview, active module setting) and draws:
     - Target bounding box: **Cyan** (`0xffffeb2c` ABGR) for Eye, **Yellow** (`0xff30dbff`) for Face, **Purple** (`0xffff82e6`) for Torso.
     - Status badge (top-left): mode glyph, upright-facing white orientation notch, and measured rate in samples/sec (up to 20 Hz).
     - Half-press diagnostics in Mode `M` (`t7_marks` / `t7_after`): center crosshair, box corner marks, and status bar (**Green** `0xff42ff82` when display and metering centers match; **Amber/Blue/Red/Gray** for intermediate/mismatch/fallback states).

3. **AF / Metering Routing ([`src/runtime/route.h`](src/runtime/route.h), [`src/runtime/read.h`](src/runtime/read.h), [`src/runtime/press.h`](src/runtime/press.h))**
   - Active only in Mode `M` (`mode == 4`), under **Auto-area AF** (`fm == 0`), when a valid, unexpired target is held at half-press.
   - `tenaf_select` runs the camera's original selector first. Only when stock classification is the 5×5 automatic grid (`0`) and the native gate is open (`0`) within the same active call stack (`t8_nested`) does it route to a single selected rectangle (`9`) via a one-shot stack-anchored handoff (`t8_take`).
   - Only the caller's temporary metering copy is substituted; global face state, AE, lens control, EXIF, and non-Auto-area modes (Zone, Select, Snap, etc.) remain untouched.
   - If no confirmed target is available, the camera seamlessly uses its stock AF path.

### 2.3 Pacing, Continuity, Orientation, and Fallback

- **Adaptive pacing ([`src/runtime/pace.h`](src/runtime/pace.h)):** Targets **5 Hz** (`T9_SEARCH = 200 ms`) during idle search and **10 Hz** (`TN_MS = 100 ms`) while tracking or probing a credible proposal. A newly detected native face can wake idle search early (`t9_wake`).
- **Temporal continuity ([`src/runtime/continuity.h`](src/runtime/continuity.h)):** Samples a coarse 16×10 brightness grid across the frame. If a single inference pass misses on a visually consistent scene, the last valid box can be bridged for up to **320 ms** (`T10_HOLD`) from its original sample timestamp; scene cuts or large local changes veto reuse.
- **Orientation tracking:** Reads camera posture live from the electronic level (`FW_LEVEL`) without mutating it, rotating inference input between landscape (`80×56`) and upright portrait (`56×80`) and bumping `view_epoch` on orientation changes.
- **Watchdog & fallback:** An async job exceeding its **180 ms** deadline (`T5_DEADLINE`), exceeding 15 ms in a single slice, or reporting an error triggers `t5_recover`, temporarily falling back with a **2,000 ms** retry interval (`T5_RETRY`) and reflecting fallback status accurately on the HUD badge.

### 2.4 TENAF Module & Settings State (`src/TENAF/`)

[`src/TENAF/module.toml`](src/TENAF/module.toml) registers the `TENAF` GRKit settings page (`version = 3`, `order = 90`, live-view-only layer `order = 25`) with localized labels in [`src/TENAF/text/`](src/TENAF/text) (`en`, `ko`, `ja`, `es`, `zh-Hans`, `zh-Hant`).

The setting key stored in `GRKIT/STATE.TXT` is `crc32("TENAF.MODE") % 1_000_000_000 = 55959817`:

| Value | English Label | Korean Label | CLI `--mode` | Behavior |
|---:|---|---|---|---|
| `0` | Off | 꺼짐 | — | Disabled |
| `1` | Display | 표시만 | — | Synchronous display only |
| `2` | Display + AF | 표시 + AF | — | Synchronous display + AF (module default) |
| `3` | Async view | 비동기 표시 | `B` (CLI default) | Asynchronous display only |
| `4` | Async AF | 비동기 AF | `M` | Asynchronous display + half-press AF routing |

---

## 3. Neural Network Pipeline and Weights

SD 13 is a target-localization pipeline operating purely on live-view luminance (Y) frames (it does not perform identity recognition).

### 3.1 Four-Stage Inference Cascade

1. **`joint` (80×56 landscape / 56×80 portrait):** Searches the full live-view frame simultaneously for face and torso candidates.
2. **`track` (48×48 crop):** Re-verifies candidate face crops (either from `joint` proposals, previous confirmed tracks, or the camera's native face detector).
3. **`eye` (48×48 crop):** Predicts eye/nose locations and occlusion. If a reliable eye is found, it takes priority; when both eyes are visible, head orientation and support scores select the closer eye. If eye evidence is insufficient, the confirmed face box is used.
4. **`confirm` (32×40 crop):** If no face is confirmed, verifies torso proposals. If no target passes confidence thresholds, control returns to the camera's stock AF.

### 3.2 Quantized Integer Weights & Regeneration

| Network | Role | Conv MACs / pass | Generated C Header |
|---|---|---:|---|
| `joint` | Joint face + torso search | 3,066,560 | [`src/runtime/t6_weights.h`](src/runtime/t6_weights.h) |
| `track` | Face verification | 524,736 | [`src/runtime/t6_weights.h`](src/runtime/t6_weights.h) |
| `eye` | Eye/nose localization & occlusion | 2,695,680 | [`src/runtime/ten_eye.h`](src/runtime/ten_eye.h) |
| `confirm` | Torso verification | 514,560 | [`src/runtime/ten_confirm.h`](src/runtime/ten_confirm.h) |

- [`weights/sd13.npz`](weights/sd13.npz) holds 164 `float32`/`int64` tensors and BatchNorm statistics (trained on Apple Silicon using MLX). It is **never copied to the SD card**; the C headers embed packed Q10 signed 16-bit weights (`* 1024`) and Q18 `s32` biases (`* 262144`) with BatchNorm fused into Conv weights and checked against `int32` accumulator overflow.
- [`src/runtime/ten_body.h`](src/runtime/ten_body.h) is a legacy build input retained for the earlier torso path.
- To independently verify that [`weights/sd13.npz`](weights/sd13.npz) reproduces all three generated headers byte-for-byte (optional; not required for building an SD card; tested with Python 3.11, NumPy 2.4.6, PyTorch 2.16.0):

```sh
python3 -m venv .verify
.verify/bin/python -m pip install numpy torch
.verify/bin/python -m tools.export_weights
```

---

## 4. Benchmarks and Pre-Release Verification

### 4.1 Single-Search Comparison (SD 12 vs SD 13)

The table below compares standalone search output on identical scenes (3rd pass of three repeated inputs; false positives counted if a box appeared on any of the three passes). **These numbers measure detection alignment, not optical lens focus hit rate.**

| Evaluation Condition | SD 12 | SD 13 |
|---|---:|---:|
| Private eval photos — target region match | 500 / 1,000 | 510 / 1,000 |
| Open Images — face hit | 256 / 600 | 290 / 600 |
| Open Images — occluded largest face hit | 79 / 206 | 95 / 206 |
| AFLW2000-3D — closer eye hit estimate | 411 / 1,212 | 525 / 1,212 |
| No-person audit photos — false positives *(lower is better)* | 92 / 2,000 | 119 / 2,000 |

See [docs/MODEL.md](docs/MODEL.md) for the full 9-benchmark table (including WIDER FACE, WFLW, COCO, private control baseline, confidence intervals, and portrait eye-hit trade-offs) and dataset details. Private photos, per-image annotations, and personal camera backups are not published.

### 4.2 Bit-Exactness and Simulation Checks

- **Payload determinism:** All 12 files under `SCRIPT/` (`2,077,035` bytes) must match the reference `gr4-1.21` SHA-256 digests in [`reference.json`](reference.json) before staging succeeds.
- **Integer parity:** All `2,673,816` quantized integer outputs matched identically between the Mac GPU reference and the C implementation.
- **ARM half-press simulation:** Across 1,000 single-search frames, `541` routed half-press metering to the displayed AI target and `459` fell back to stock AF. All `541 / 541` displayed and delivered centers matched exactly (`29 / 541` did not overlap the reference region). Among `119` false-positive no-person frames, `118` also routed to the AI position in simulated half-press.
- **Host & media validation:** Existing builds written to 128 GB and 256 GB cards were verified via read-only remounts; the public installer was validated against mock media and GRKit's in-memory settings installer ([`tests/install_test.c`](tests/install_test.c)). Real-camera long-term stability, thermal behavior, battery impact, and optical focus accuracy are not guaranteed by these checks.

---

## 5. Build, Verification, and SD Card Safety Pipeline

### 5.1 Tested Toolchain

The deterministic reference build was verified on **Apple Silicon macOS** with:

- Python 3.11+
- Git & `curl`
- Apple Clang `21.0.0` (Xcode Command Line Tools)
- Rust `1.99.0` (`rustup toolchain install 1.99.0 --profile minimal`)
- LLD `19.1.7` bundled via `ziglang==0.14.1`

Because `tenaf.py prepare` verifies every compiled output byte against [`reference.json`](reference.json), different compiler or linker versions can produce mismatched hashes and abort staging safely before any card is touched.

### 5.2 What `tenaf.py prepare` Verifies

1. **Local source integrity (`tools/build.py:check_inputs`):** Hashes `weights/sd13.npz`, every file under `src/`, and `tools/bind_121.rs` against [`reference.json`](reference.json) and rejects extra/missing files or symlinks.
2. **Upstream release & signature check (`tools/upstream.py`):** Queries GitHub's latest stable release of `ahonn/GRKit` (unless `--pinned` or `--grkit-zip` is given), verifies `tag_name == v1.8.2`, asset URL, SHA-256 digest, and `RELEASE.JSON`. Clones commit `f34203141ef80125922cd2d178f1340538736990` via sparse checkout, builds upstream `grkit-cli`, and runs `grkit verify` to confirm the official signature and `gr4-1.21` support.
3. **Local compilation & in-memory host check:** Applies `tools/bind_121.rs` (against verified read-only `fwdc248b.bin`), applies `src/grkit.patch`, copies `src/runtime/*.h`, runs `cargo test -p grkit-core --test generated`, compiles the `gr4-1.21` runtime and `TENAF.GRM`, and compiles + executes [`tests/install_test.c`](tests/install_test.c) to verify module registration and both `M`/`B` state files.
4. **Closed-set staging (`out/SD_ROOT` + `out/manifest.json`):** Verifies all 12 `SCRIPT/` hashes, generates `GRKIT/STATE.TXT` for the selected mode (`B` or `M`), optionally adds the 2 official activation files (`00078560.636`, `DEVELOP.MOD`), and atomically renames the verified staging tree into `--out` (never overwriting an existing `--out`).

### 5.3 Advanced `tenaf.py` Options

| Option / Subcommand | Purpose |
|---|---|
| `prepare --firmware <path>` | Build from local `fwdc248b.bin` or official GR IV 1.21 ZIP (read-only) |
| `prepare --package <path>` | Stage from an owner-supplied `GR-IV-121-SD-13-Mixed.zip` (Python stdlib only; no compiler or firmware needed) |
| `prepare --mode B\|M` | Initial mode written to `GRKIT/STATE.TXT` (`B` default) |
| `prepare --enable-scripts` | Include `00078560.636` and `DEVELOP.MOD` for first-time MENU activation (15 files instead of 13) |
| `prepare --pinned` | Download pinned `v1.8.2` directly instead of checking GitHub's latest release API |
| `prepare --grkit-zip <path>` | Supply a locally downloaded `GRKit-1.8.2-gr4.zip` |
| `prepare --source <path> --offline` | Fully offline build using a local GRKit Git clone (with `v1.8.2` tag), `--grkit-zip`, and local Cargo cache |
| `prepare --clang <path> --lld <path>` | Override compiler / linker paths |
| `--out <dir>` | Custom staging directory (supported by `prepare`, `check`, `install`, `verify`; default `./out`) |
| `verify --card <path>` | Verify a manually copied SD card against `--out` **before first camera boot** |

### 5.4 macOS SD Card Guardrails (`tools/mac.py`, `tools/card.py`)

Direct card operations (`install`, `verify`, `restore`) enforce strict macOS `diskutil` safety checks:

- **Removable exFAT only:** Accepts only a physical, removable, ejectable, single-mounted `exfat` partition under `/Volumes` with a `VolumeUUID` (`OSInternalMedia == False`, built-in SDXC or external USB bus). Never formats disks and rejects fixed/system/APFS drives or symlinks.
- **Scoped file touch:** Only inspects and swaps top-level `SCRIPT`, `GRKIT`, `00078560.636`, `DEVELOP.MOD` (and their macOS `._*` AppleDouble companions). `DCIM/` and all other folders are completely untouched.
- **Root `.bin` guard:** Refuses `--enable-scripts` installation if any `.bin` file exists at the card root (preventing accidental firmware flashing on MENU boot).
- **Preview-first & dual backup:** Dry-run preview is default; `--apply` writes; `--replace` is required to replace existing configurations. Before replacing, the tool creates both a SHA-256-verified local backup ZIP in `~/TENAF-backups/` and an on-card backup under `AF13B###/BEFORE` with `CONTENTS.JSON` and `DONE.TXT`.
- **Interrupt rollback & read-only verify:** Handles macOS implicit AppleDouble renames cleanly and rolls back on any mid-swap error. After writing and `os.sync()`, unmounts the partition, remounts **read-only**, re-hashes the entire deployed tree and backup copy, and only then ejects the disk.
- **Verified restore:** `tenaf.py restore --card ... --backup AF13B### [--apply]` verifies volume UUID, backup manifest, and immutable SD 13 runtime files (allowing mutable post-boot files such as removed `FRESH.TXT` or logs) before restoring the prior state and archiving the current setup.

---

## 6. Repository Layout and Tests

```text
.
├── tenaf.py                  # Main CLI entry point (prepare / check / install / verify / restore)
├── reference.json            # Pinned commit, firmware hash, source hashes, and 12 payload hashes
├── weights/sd13.npz          # SD 13 neural network weights & BN statistics (164 tensors)
├── src/
│   ├── grkit.patch           # Patch applied to pinned GRKit v1.8.2 (gr4-1.21 hooks, RAM & UI wiring)
│   ├── runtime/              # On-camera C/ARM inference, pacing, continuity, overlay & AF routing
│   └── TENAF/                # GRKit module manifest, stub, icons, and 6-language UI strings
├── tools/
│   ├── build.py              # Input verification, upstream checkout, compilation & staging
│   ├── bind_121.rs           # Local read-only 1.21 hook instruction binder
│   ├── upstream.py           # Official GRKit release fetching and signature/hash verification
│   ├── card.py               # Scoped SD swap, dual backup, rollback & restore logic
│   ├── mac.py                # macOS diskutil removable-media guard, read-only remount & eject
│   ├── common.py             # Shared hashing, closed-set manifest & staging checks
│   └── export_weights.py     # Optional NPZ -> C integer header reproduction & verification
├── tests/
│   ├── test_install.py       # Unit/regression suite (staging, rollback, provenance, macOS guards)
│   └── install_test.c        # Host C test exercising GRKit module registration & M/B state files
└── docs/
    ├── INSTALL.en.md         # Detailed English installation, manual copy, offline & recovery guide
    ├── INSTALL.ko.md         # Detailed Korean installation, manual copy, offline & recovery guide
    └── MODEL.md              # Full model architecture, training sets, 9-benchmark table & limits
```

### Running the Regression Tests

No camera, firmware download, or mounted SD card is required for the standard test suite:

```sh
python3 -m unittest discover -s tests -v
```

To run the optional integration check against a prepared first-activation staging directory (`--enable-scripts`):

```sh
TENAF_STAGE=out python3 -m unittest discover -s tests -v
```
