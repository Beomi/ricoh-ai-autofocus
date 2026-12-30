# Notices and provenance

## Software and weights

TENAF SD 13 is an independent, modified application based on [GRKit v1.8.2](https://github.com/ahonn/GRKit/tree/f34203141ef80125922cd2d178f1340538736990), copyright © 2026 Yuexun Jiang and contributors. GRKit and this project's software use the [GNU Affero General Public License, version 3 only](LICENSE). This includes the modifications, the build and installation scripts, and the contributor's rights, where applicable, in the SD 13 numerical parameters and generated coefficients. There is no warranty.

Beomi's TENAF changes, published 2026-12-31, add GR IV 1.21 target integration, an in-memory AF job, live-view inference, overlay and metering logic, a module and a local build and card utility. The modified upstream files are identified in [the patch](src/grkit.patch). [New runtime sources](src/runtime), [the module](src/TENAF), [the weights](weights/sd13.npz) and [the local build step](tools/bind_121.rs) accompany them. The upstream source is fetched at the exact revision in [reference.json](reference.json). No upstream repository history is included.

This code is separate from the official GRKit distribution. It is not endorsed by Ricoh Imaging or the GRKit authors. RICOH and GR are trademarks of their respective owners. The upstream GRKit name is used here to identify a dependency. Its logo, branding and app artwork are not part of this distribution.

## What the local build reads

The owner supplies the official 1.21 input under the applicable [Ricoh software agreement](https://www.ricoh-imaging.co.jp/english/support/digital/gr4_s.html). The agreement limits reproduction, modification, reverse engineering and transfer. Do not assume a right to use or distribute Ricoh software merely because the camera is not flashed.

See the [upstream license notice](https://raw.githubusercontent.com/ahonn/GRKit/v1.8.2/resources/LICENSES.md) for third-party components and the firmware identification data in compiled cores. The repository intentionally excludes Ricoh firmware, disassembly, reference instruction bytes for the new integration, GRKit release archives, activation files, compiled cores and complete card images. This license grants no rights in Ricoh software. Keep generated packages local. Review all applicable rights and source-distribution obligations before sharing anything you build.

## Training and evaluation

The weights are for finding focus targets. Private photos and automatically produced labels were used with permission to publish the **model**. No right to the photographs is granted. Per-photo records, image previews, user settings and backups are excluded. A trained model is derived data and is not a guarantee of anonymity.

- [Open Images](https://storage.googleapis.com/openimages/web/download_v6.html), annotations by Google LLC under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The [dataset notice](https://storage.googleapis.com/openimages/web/factsfigures.html) describes image licenses and verification limitations. The new sample used images marked CC BY 2.0 and converted annotations into AF targets.
- [COCO](https://cocodataset.org/#termsofuse), Lin et al. The added training subset used the 2017 Attribution License category. Person boxes and keypoints were transformed into torso targets.
- [WIDER FACE](https://arxiv.org/abs/1511.06523), Yang et al., and [WFLW](https://github.com/wywu/LAB), Wu et al. Bounding boxes, pose, occlusion flags and landmark labels were used for research. WFLW shares source imagery with WIDER FACE.
- Other checks used BioID, AFLW2000-3D and tracking sequences including OTB. Apple Vision supplied automatic references for the private set. The assisted-input simulation used YuNet and a camera-specific proxy; neither is shipped as an additional on-camera model.

Training sources, annotations, third-party software and evaluation images retain their own terms. No dataset is bundled or relicensed here. This notice does not establish permission for downstream uses of third-party material.
