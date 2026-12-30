# Ricoh AI Autofocus

**Experimental SD-card AI subject tracking for the standard RICOH GR IV (official firmware 1.21)**

[한국어 README](README.ko.md) · [Technical Details](TECHNICAL_DETAILS.md) · [Detailed Setup & Recovery](docs/INSTALL.en.md) · [Model & Benchmarks](docs/MODEL.md) · [Notices & License](NOTICE.md)

---

## What It Does

Ricoh AI Autofocus adds real-time AI person tracking to your **standard RICOH GR IV (firmware 1.21)** directly from an SD card—**without flashing your camera's firmware**.

Even before you half-press the shutter, it tracks people in the frame and highlights the most reliable target it can see (**Eye → Face → Torso**):

- **Mode `B` (`Async view` — Display only):** Draws the tracking box on the screen without touching autofocus. Best for trying it out safely first.
- **Mode `M` (`Async AF` — Display + AF):** Hands the tracked position to your camera's **Auto-area AF** when you half-press the shutter. If no person is confidently detected, your camera automatically falls back to its normal autofocus.

> [!WARNING]
> **Please read before trying this**
> - **Standard RICOH GR IV on official firmware `1.21` only.** Do not use this on GR IV HDF, Monochrome, or any other firmware version.
> - **Experimental build:** Local builds, simulated metering, and card verification have been completed, but real-world focus hit rate, heat, and long-term camera stability are not yet field-verified. False tracking boxes can appear on empty backgrounds (and in Mode `M` may focus there). **Always test on a spare SD card in Mode `B` first** before any important shoot.
> - **One-time camera setting:** This installation never flashes firmware; it loads from the SD card into RAM at boot. However, enabling SD scripts for the first time turns on a **camera setting that stays enabled even after you remove the card** (you can turn it off anytime using GRKit's removal steps).
> - **Why you build locally:** Because of [Ricoh's software terms](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html) and [GRKit's license notice](https://raw.githubusercontent.com/ahonn/GRKit/v1.8.2/resources/LICENSES.md), this repository does not distribute firmware files, prebuilt camera binaries, or ready-to-copy SD card ZIPs. Chrome or the Mac helper builds a verified package locally using your own authorized copy of official `1.21` firmware (read-only—never uploaded and never copied to your SD card). Do **not** copy just `TENAF.GRM` or the model weight file (`.npz`) onto a stock GRKit card, and do not mix existing GRKit modules or recipes with this package.
> - Check your rights under [Ricoh's software terms](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html), [GRKit's terms](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/TERMS.md), and the [GRKit recovery guide](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/RECOVERY.md) before proceeding.

---

## Install in desktop Chrome

[**Open the SD card installer**](https://beomi.github.io/ricoh-ai-autofocus/?lang=en) · [How the browser build works](web/README.md)

1. On your computer, select the official GR IV **1.21** ZIP or `fwdc248b.bin`. Chrome builds the files locally with WebAssembly. You can also choose an existing `out/SD_ROOT` or the verified AI Autofocus ZIP.
2. The web installer defaults to **M (half-press AF)**. Choose **B** to test tracking without changing focus. Leave first use on only if the camera needs SD script activation. Back up a spare exFAT card initialized by the camera. Allow at least 32 MB free.
3. Click **Choose SD card & install**, select the card root containing `DCIM`, and grant write access. Chrome verifies the files after writing. Safely eject in your OS and follow Step 4 below.

Chrome cannot confirm the physical device, available space or format, remount or eject the card. Existing setups and root-level `.bin` files stop installation. Use the Mac CLI below for backups, replacement or recovery.

## What You Need for the Mac CLI

1. A **standard RICOH GR IV** running official firmware **1.21**, with a **charged battery**
2. A **spare SD card** already formatted as **exFAT** (back up any photos or settings first—this tool never formats cards) and an SD card reader
3. A **Mac** (direct card writing and verification is built for macOS; tested on Apple Silicon)
4. Your own authorized copy of **official RICOH GR IV firmware `1.21`** (the ZIP or `fwdc248b.bin`) from [Ricoh's official download page](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html) — keep it on your Mac only (**never put it on your SD card**)
5. Free Mac tools installed once: Xcode Command Line Tools, [Python 3.11+](https://www.python.org/downloads/macos/), and [Rust (`rustup`)](https://rustup.rs/)

---

## Step-by-Step Guide

### Step 1: One-Time Mac Setup

If `git --version` or `clang --version` is not available on your Mac, run `xcode-select --install` first. Once Python and `rustup` are installed, run these commands in Terminal:

```sh
git clone https://github.com/Beomi/ricoh-ai-autofocus.git
cd ricoh-ai-autofocus
rustup toolchain install 1.99.0 --profile minimal
python3 -m venv .venv
.venv/bin/python -m pip install ziglang==0.14.1
```

> [!TIP]
> Already have a prebuilt local AI Autofocus package ZIP? You can skip installing Rust/Clang and use `python3` directly—see [Detailed Setup & Recovery](docs/INSTALL.en.md#prepare-on-the-mac).

---

### Step 2: Prepare the SD Card Files on Your Mac

This step builds and verifies everything inside a local `out/SD_ROOT` folder on your Mac. **Nothing is written to your SD card yet.**

Replace `$HOME/Downloads/fwdc248b.bin` with the actual path to your downloaded `1.21` firmware file (`.bin` or official `.zip`).

#### Case A: First time using GRKit / AI Autofocus on this camera

Use `--enable-scripts` so the card includes the one-time activation files, and start safely in display-only **Mode `B`**:

```sh
.venv/bin/python tenaf.py prepare \
  --firmware "$HOME/Downloads/fwdc248b.bin" \
  --enable-scripts --mode B
.venv/bin/python tenaf.py check
```

#### Case B: SD scripts are already enabled on this camera (or making a second card)

Leave out `--enable-scripts`. Start with `--mode B` (display only) or `--mode M` (AF active):

```sh
.venv/bin/python tenaf.py prepare \
  --firmware "$HOME/Downloads/fwdc248b.bin" \
  --mode B
.venv/bin/python tenaf.py check
```

*(Need to prepare a second configuration later? Pass a new folder like `--out out-m` to `prepare`, `check`, and `install`.)*

---

### Step 3: Write Safely to Your SD Card

1. Insert your SD card into your Mac and check its name in **Finder** (for example, `Untitled` → `/Volumes/Untitled`).
2. Replace `Untitled` below with your card's real name and run the **preview** command first (this changes nothing):

```sh
.venv/bin/python tenaf.py install --card "/Volumes/Untitled"
```

3. Check the printed card name, size, mode, and activation flag. When everything looks right, run the install command with `--apply`:

```sh
.venv/bin/python tenaf.py install --card "/Volumes/Untitled" --apply
```

What the installer does for you:
- Leaves your photos (`DCIM/`) completely untouched.
- **Stops safely** if the card already has an older GRKit or script setup. If you want to back up and replace that old setup (no merging of old modules/recipes), run with `--replace --apply`. Your old setup is backed up both to `~/TENAF-backups/` on your Mac and to a folder like `AF13B001/BEFORE` on the card—**write down the printed backup ID**.
- Remounts the card **read-only**, verifies every file, and **safely ejects** it automatically. **Wait for the completion message before unplugging the card.**

---

### Step 4: Turn On Your Camera

#### If this is your first-time activation (`--enable-scripts`) — *once per camera*

1. **Double-check that there is NO firmware `.bin` file in the top-level folder of the SD card.** *(Keep the `.BIN` files inside `SCRIPT/GRKIT/`—those are part of the app.)*
2. With your camera **turned off**, insert the SD card.
3. **Hold down the `MENU` button** while pressing the **Power** button.
4. Wait until the screen displays **Mode Set Command → Script Enable → Complete** and the camera turns itself off automatically.
5. From now on, power the camera on **normally (without holding `MENU`)**. *(After activation finishes, you may optionally remove the two top-level files `00078560.636` and `DEVELOP.MOD`, keeping `SCRIPT/` and `GRKIT/`.)*

> [!CAUTION]
> If a firmware update confirmation screen ever appears, **do not confirm it**. If an official firmware update has already started, do not touch the power button or battery—follow Ricoh's official instructions.

#### If SD scripts are already enabled (and every normal boot afterward)

1. Insert the SD card and turn the camera on **normally (do not hold `MENU`)**.
2. Wait a few seconds after power-on for AI Autofocus to finish loading (the very first startup takes slightly longer).

---

### Step 5: Camera Settings & Everyday Use

Set your GR IV to:
- **Focus Mode:** `Auto-area AF`
- **Face/Eye Detection:** `Auto-area AF only`
- **Aspect Ratio & Focal Length:** `3:2` and `28 mm` (no crop)

#### Switching Modes on the Camera

Open the GRKit menu → **TENAF** and choose:
- **Async view (`B`)** — Display only. Test this first across landscape, both portrait orientations, side profiles, and empty backgrounds.
- **Async AF (`M`)** — Display + half-press AF.

#### Reading the Screen

| On-screen color | What it means |
|---|---|
| **Cyan box** | Eye *(highest priority)* |
| **Yellow box** | Face |
| **Purple box** | Torso |
| **Green bar** *(at half-press in Mode `M`)* | Metering center matched the tracked box *(zoom in during playback to check real sharpness)* |

- In **Mode `M`**, half-pressing locks onto the last valid tracked box. If a box mistakenly appears on an empty background, release the half-press and reacquire.
- If the camera becomes unusually warm or sluggish, turn it off and stop using AI Autofocus.

---

## Quick Option Cheat Sheet

| Goal | What to run |
|---|---|
| First time on this camera *(start safely)* | `prepare ... --enable-scripts --mode B` |
| Already enabled — display-only testing | `prepare ... --mode B` |
| Already enabled — AI autofocus on half-press | `prepare ... --mode M` |
| Replace an existing GRKit/script card *(with backup)* | `install --card "/Volumes/..." --replace --apply` |
| Undo a replacement on the same card | `restore --card "/Volumes/..." --backup AF13B001 --apply` |

---

## Undoing Changes & Troubleshooting

- **Just want normal camera behavior?** Turn **TENAF → Off** in the GRKit menu, or simply switch back to a regular SD card.
- **Want to restore a card you replaced?** Preview first, then restore using the exact backup ID printed during install (for example `AF13B001`):

  ```sh
  .venv/bin/python tenaf.py restore --card "/Volumes/Untitled" --backup AF13B001
  .venv/bin/python tenaf.py restore --card "/Volumes/Untitled" --backup AF13B001 --apply
  ```

- **Camera won't boot normally?** First verify no official firmware update is running. Once the camera is completely off, remove the SD card and turn the camera on without a card. Never force the lens. See the [GRKit recovery guide](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/RECOVERY.md).
- **Want to turn off the camera's SD script setting completely?** Follow [GRKit's removal instructions](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/INSTALLATION-GR4.md#remove-grkit) (always make sure no firmware `.bin` file is at the card root before any `MENU` boot).

---

## Further Reading & License

- **[TECHNICAL_DETAILS.md](TECHNICAL_DETAILS.md)** — Runtime architecture, GRKit hooks, 4-stage neural network pipeline, benchmarks, reproducible build verification, and regression tests
- **[docs/INSTALL.en.md](docs/INSTALL.en.md)** ([한국어](docs/INSTALL.ko.md)) — Detailed installation, offline/pinned builds, manual SD copy, and recovery
- **[docs/MODEL.md](docs/MODEL.md)** — Model overview, evaluation results, and limitations
- **[NOTICE.md](NOTICE.md)** & **[LICENSE](LICENSE)** — Licensed under **GNU AGPL v3 only**

*This project is developed independently of RICOH IMAGING and the GRKit authors. It is not an official release or officially supported product.*
