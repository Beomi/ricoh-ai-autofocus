# Chrome installer

[Open the installer](https://beomi.github.io/ricoh-ai-autofocus/) · [한국어 사용법](../README.ko.md#pc용-크롬에서-바로-설치) · [English instructions](../README.md#install-in-desktop-chrome)

## Build and test the site

Run from the repository root with Python 3.11+ and Node 22+. The default build reuses pinned public toolchain assets from the Pages branch. It reads no local camera files.

```sh
git fetch origin refs/heads/gh-pages:refs/remotes/origin/gh-pages
python3 web/build.py
node --test tests/web.test.mjs
python3 -m http.server --bind 127.0.0.1 -d dist 8000
```

Open `http://127.0.0.1:8000/` in desktop Chrome. Only serve `dist/`. To exercise the full build locally with an authorized 1.21 input, install Chrome and run the following. The test intercepts requests locally and substitutes isolated browser storage for the picker. It checks the default M mode with all 15 first-use files, the 13-file B configuration and rejection of reinstallation.

```sh
npm install --prefix .verify --no-save playwright-core@1.66.1
NODE_PATH="$PWD/.verify/node_modules" node web/check.mjs "$HOME/Downloads/fwdc248b.bin"
```

For a **private offline** single-file installer, run `python3 web/build.py --offline out` after preparing a verified staging tree with `--enable-scripts`. Open `out/TENAF-offline.html` in Chrome. This file contains your local build. Do not share or publish it.

## What runs where

- Release preparation uses the CLI's pinned upstream checkout, Rust tools and Apple Clang to lower the reviewed C to ARM assembly. It removes firmware-dependent data and substitutes input slots before publishing. The intermediate assembly, linker scripts, fixed layout and compiler tools are public. No complete camera executable or user firmware is served.
- The page verifies the selected ZIP member or BIN against [reference.json](../reference.json). A dedicated worker uses the [GRKit 1.8.2](https://github.com/ahonn/GRKit/tree/f34203141ef80125922cd2d178f1340538736990) Rust WebAssembly adapter to read the verified image. LLVM MC assembles 13 translation units and LLD links six targets in memory. The adapter produces the TENAF module, GRKit scripts and optional activation files. There is no runtime C frontend or Cargo download. The browser can also load a verified AI Autofocus ZIP or prepared SD_ROOT folder.
- The installer only writes allowlisted, hash-verified files. It checks for a DCIM directory, conflicts and root BINs, writes dependencies before startup and activation, and re-reads every file. Failure triggers best-effort cleanup of new, unchanged files and empty directories. No recursive removal. Do not unplug mid-write. A disconnect or tab crash can leave a partial install.
- The browser cannot identify the device, check exFAT, guarantee available space, flush physical caches, remount, back up an existing setup or eject. Use the [Mac CLI](../docs/INSTALL.en.md) when those checks or replacement are needed. Never select a folder on your computer as the target.

## Rebuild the compiler assets

Use the [Mac build prerequisites](../docs/INSTALL.en.md) including the pinned Apple Clang, Zig and Rust versions, plus CMake prerequisites and Node. This step needs a private licensed input to reproduce the native reference build. Keep all temporary files local.

```sh
rustup target add wasm32-unknown-unknown --toolchain 1.99.0
bash web/compiler/toolchain.sh
.venv/bin/python web/compiler/prepare.py --toolchain .verify/toolchain --firmware "$HOME/Downloads/fwdc248b.bin"
python3 web/build.py
```

The toolchain script builds LLVM 19.1.7 with Emscripten 4.0.15. The preparation step uses [the project patch](../src/grkit.patch) and copies the pinned GRKit ELF reader and module converter into a disposable grkit-wasm crate. It writes assets under ignored `.cache/browser/` and updates `web/compiler/assets.json`. The version comment in the linked ELF matches the reference Zig LLD build for byte comparison. Review the hash changes and repeat the Chrome test before publishing. The project license and third-party notices are included in the site.

## Deployment

After pushing the source and verifying the build, run `bash web/publish.sh` with write access to this repository. The script creates a commit from the contents of `dist/` on `gh-pages` and performs a normal push. GitHub Pages serves that branch at its root. The main working tree and local packages are excluded.
