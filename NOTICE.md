# Notices and provenance

## Software and weights

Ricoh AI Autofocus (on-camera module `TENAF`) is an independent, modified application based on [GRKit v1.8.2](https://github.com/ahonn/GRKit/tree/f34203141ef80125922cd2d178f1340538736990), copyright © 2026 Yuexun Jiang and contributors. GRKit and this project's software use the [GNU Affero General Public License, version 3 only](LICENSE). This includes the modifications, the build and installation scripts, and the contributor's rights, where applicable, in the AI Autofocus numerical parameters and generated coefficients. There is no warranty.

Beomi's TENAF changes, published 2026-12-31, add GR IV 1.21 target integration, an in-memory AF job, live-view inference, overlay and metering logic, a module and a local build and card utility. The modified upstream files are identified in [the patch](src/grkit.patch). [New runtime sources](src/runtime), [the module](src/TENAF), [the weights](weights/sd13.npz) and [the local build step](tools/bind_121.rs) accompany them. The upstream source is fetched at the exact revision in [reference.json](reference.json). No upstream repository history is included.

This code is separate from the official GRKit distribution. It is not endorsed by Ricoh Imaging or the GRKit authors. RICOH and GR are trademarks of their respective owners. The upstream GRKit name is used here to identify a dependency. Its logo, branding and app artwork are not part of this distribution.

## What the local build reads

The owner supplies the official 1.21 input under the applicable [Ricoh software agreement](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html). The agreement limits reproduction, modification, reverse engineering and transfer. Do not assume a right to use or distribute Ricoh software merely because the camera is not flashed.

See the [upstream license notice](https://raw.githubusercontent.com/ahonn/GRKit/v1.8.2/resources/LICENSES.md) for third-party components and the firmware identification data in compiled cores. The repository intentionally excludes Ricoh firmware, disassembly, reference instruction bytes for the new integration, GRKit release archives, activation files, compiled cores and complete card images. This license grants no rights in Ricoh software. Keep generated packages local. Review all applicable rights and source-distribution obligations before sharing anything you build.

## Model weights and third-party attributions

The weights are for finding focus targets. No rights to any photographs or external datasets are granted. Per-photo records, image previews, user settings and backups are excluded. A derived model is not a guarantee of anonymity.

- [Open Images](https://storage.googleapis.com/openimages/web/download_v6.html), annotations by Google LLC under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) (see the [dataset notice](https://storage.googleapis.com/openimages/web/factsfigures.html) for image license details).
- [COCO](https://cocodataset.org/#termsofuse), Lin et al. (2017 Attribution License).
- [WIDER FACE](https://arxiv.org/abs/1511.06523), Yang et al., and [WFLW](https://github.com/wywu/LAB), Wu et al.
- Evaluation references: BioID, AFLW2000-3D, OTB, and Apple Vision.

External datasets, annotations, third-party software and evaluation images retain their own terms. No dataset is bundled or relicensed here. This notice does not establish permission for downstream uses of third-party material.

## Browser build

The web installer (2026-12-31) adds a browser interface and a WebAssembly build pipeline. [Source and build instructions](https://github.com/Beomi/ricoh-ai-autofocus/tree/main/web) include the browser adapter and changes to the pinned [GRKit source](https://github.com/ahonn/GRKit/tree/f34203141ef80125922cd2d178f1340538736990). The browser assembles intermediate sources with [LLVM MC and LLD 19.1.7](https://github.com/llvm/llvm-project/tree/llvmorg-19.1.7), built with [Emscripten 4.0.15](https://github.com/emscripten-core/emscripten/tree/4.0.15). The non-executable linker version comment is normalized for compatibility with the tested Zig toolchain. GRKit runtime artwork includes Roboto Condensed under SIL OFL 1.1. The site includes [third-party licenses](https://beomi.github.io/ricoh-ai-autofocus/ThirdParty.txt) and the [AGPL license](https://beomi.github.io/ricoh-ai-autofocus/LICENSE.txt).
