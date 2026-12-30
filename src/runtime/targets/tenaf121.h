// SPDX-License-Identifier: AGPL-3.0-only
// GR IV 1.21 only. Address of the return from the primary metering read.
#if !defined(GRKIT_TARGET_GR4_121)
#error "TENAF needs the GR IV 1.21 layout"
#endif
#define TN_METER_CALLER FIRMWARE(0x5361b734)

#define TN_DECISION_CALLER FIRMWARE(0x5360f610)
#define TN_AUX_1 FIRMWARE(0x536129f0)
#define TN_AUX_2 FIRMWARE(0x5361d710)
#define TN_AUX_3 FIRMWARE(0x5363d8fc)
