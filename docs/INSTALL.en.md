# AI Autofocus installation and recovery

Use the [Chrome installer](https://beomi.github.io/ricoh-ai-autofocus/?lang=en) with the official 1.21 ZIP or BIN for a local browser build. See the [browser instructions](../README.md#install-in-desktop-chrome). The commands below are for the Mac CLI.

[English README](../README.md) · [한국어 README](../README.ko.md) · [한국어 설치](INSTALL.ko.md) · [Technical Details](../TECHNICAL_DETAILS.md) · [Model & limitations](MODEL.md) · [Licensing](../NOTICE.md)

**Only for a regular RICOH GR IV already running official firmware 1.21.** No HDF or Monochrome claim. The [upstream support table](https://github.com/ahonn/GRKit/blob/v1.8.2/README.md#supported-cameras) lists 1.21 as supported, separately from cameras tested on hardware. The [GR IV installation document](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/INSTALLATION-GR4.md) still says 1.11 at the top. The official GR IV v1.8.2 archive and its verified manifest include 1.21. This extension is an independent, experimental build.

> [!WARNING]
> Start with a spare card. Back up the entire card, especially photos and recipes. A boot failure, lost data, unexpected heat, or a misplaced focus point is possible. Read [GRKit's terms](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/TERMS.md), [recovery instructions](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/RECOVERY.md) and [Ricoh's software license](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html). Ricoh restricts copying, modification, reverse engineering and transfer. Proceed only where authorized. This repository grants no rights to Ricoh software.

## What changes

The camera reads an application from SD at boot. TENAF changes the active AF routing in RAM. The normal SD installation never flashes camera firmware. First-time SD script activation changes a **persistent camera setting**. Removing the card does not turn that setting off. No fast-boot firmware is required or installed.

AI Autofocus requires a modified GRKit core. A stock GRKit install cannot use this AF extension by copying just a GRM or NPZ. The original package is verified before a separate, local build. The custom build is not an official signed GRKit release. The [upstream license notice](https://raw.githubusercontent.com/ahonn/GRKit/v1.8.2/resources/LICENSES.md) explains why a core contains some firmware identification data. This repository distributes source and model weights. It omits the firmware, the activation files and ready-to-run cores.

## Prepare on the Mac

Use a charged camera and an existing exFAT SD card. Direct card operations support macOS. The tested build used Apple Silicon, Python 3.11 or newer, Git, curl, Apple Clang 21.0.0, Rust 1.99.0 and LLD 19.1.7 from ziglang 0.14.1. Install Xcode Command Line Tools, [Python](https://www.python.org/downloads/macos/) and [rustup](https://rustup.rs/) first. Different code generators can produce different outputs. The tool refuses to stage unverified output.

1. Obtain your authorized **1.21** [official Ricoh archive](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html). Keep the ZIP or its `fwdc248b.bin` on the computer. The source build reads this file locally. It does not upload it or put it at the root of the card. A different firmware version is not interchangeable.
2. Prepare a clean checkout and the build environment.

   ```sh
   git clone https://github.com/Beomi/ricoh-ai-autofocus.git
   cd ricoh-ai-autofocus
   rustup toolchain install 1.99.0 --profile minimal
   python3 -m venv .venv
   .venv/bin/python -m pip install ziglang==0.14.1
   ```

3. Choose one command. Use the actual input path. Use B for display-only testing. M also requests AF at half-press.

   **First activation on this camera**

   ```sh
   .venv/bin/python tenaf.py prepare --firmware "$HOME/Downloads/fwdc248b.bin" --enable-scripts --mode B
   ```

   **Scripts already enabled, including a second card**

   ```sh
   .venv/bin/python tenaf.py prepare --firmware "$HOME/Downloads/fwdc248b.bin" --mode M
   ```

   **If you already own the verified prebuilt AI Autofocus package ZIP**, you may skip the firmware and compiler steps. Use `python3` for all subsequent commands. Add `--enable-scripts` for first activation. A GitHub source ZIP and a standard GRKit ZIP cannot substitute for the AI Autofocus bundle.

   ```sh
   python3 tenaf.py prepare --package "$HOME/Downloads/ai-autofocus-gr4-121.zip" --mode M
   ```

4. Run `.venv/bin/python tenaf.py check`. The default output is `out/SD_ROOT` with 13 files, or 15 for first activation. Use a new `--out` path for a second build and use it with every related command. The tool checks the latest stable release, then the exact upstream archive, tag commit, official signature in the source workflow, local compatibility checks and all deployed payload hashes. If a newer release appears, review its compatibility. Use `--pinned` to download the tested version directly or supply `--grkit-zip` with the [official v1.8.2 GR IV ZIP](https://github.com/ahonn/GRKit/releases/download/v1.8.2/GRKit-1.8.2-gr4.zip). For an offline build use a local upstream clone with its tag, `--source`, `--grkit-zip`, `--offline`, and the required Rust and Cargo caches.

## Write and boot

Replace the path with the actual SD mount. The first command previews the operation. Check the card name, size, mode and activation flag. The second command writes, remounts read-only, verifies and ejects.

```sh
.venv/bin/python tenaf.py install --card "/Volumes/Untitled"
.venv/bin/python tenaf.py install --card "/Volumes/Untitled" --apply
```

If a setup already exists the second command stops. Only use `--replace --apply` if you intend to archive the entire prior startup and settings trees. No merge of other modules, recipes or settings is attempted. The installer keeps prior content under a directory such as `AF13B001/BEFORE` and, if present, in a ZIP in `~/TENAF-backups/`. Wait for the ejection message. If verification fails, keep the card out of the camera and inspect the backup.

Manual copy to an empty card is also possible. Copy the **contents** of `out/SD_ROOT` to the card root. Never copy the computer's firmware input, source tree, or `manifest.json`. Before the first boot you can run `tenaf.py verify --card "/Volumes/Untitled"` with your Python interpreter, then eject manually. Boot changes the state and first-run files.

- **First activation only.** Make sure there is no firmware `.bin` at the card root. The required BIN files inside `SCRIPT/GRKIT` stay in place. Insert the card with the camera turned off. Hold MENU while powering on. Wait for Mode Set Command, Script Enable, Complete and automatic shutdown. Then power on normally. After successful activation the two root files `00078560.636` and `DEVELOP.MOD` may be removed. If you see a firmware update prompt, do not confirm. Never interrupt an actual official firmware update.
- **Already enabled.** Power on normally without MENU. Allow time for startup, especially on the first boot. Use Auto-area AF, face/eye detection for Auto-area AF only, 3:2, and 28 mm. Choose TENAF → Async view (B) or Async AF (M) in the GRKit menu.
- Cyan marks an eye, yellow a face and purple a torso. When M is active a half-press can retain the last valid target. A green meter marker means the centers agreed in the metering path. Check actual sharpness in playback. Backgrounds can trigger AF. Release the shutter and reacquire if the target looks wrong.

## Restore and recover

Use the exact backup ID printed during installation. Restore first previews, then saves the current configuration, restores the previous card contents, verifies them and ejects. This applies only to backups created by this tool. An empty prior setup restores to no TENAF startup files.

```sh
.venv/bin/python tenaf.py restore --card "/Volumes/Untitled" --backup AF13B001
.venv/bin/python tenaf.py restore --card "/Volumes/Untitled" --backup AF13B001 --apply
```

If regular startup fails, follow [GRKit recovery](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/RECOVERY.md). With the camera completely off, remove the card and try normal startup without it. Stop using the extension if heat or delay is excessive. To disable the persistent script setting, use [the upstream removal procedure](https://github.com/ahonn/GRKit/blob/v1.8.2/resources/INSTALLATION-GR4.md#remove-grkit). Check for firmware files at the root before any MENU activation or deactivation.
