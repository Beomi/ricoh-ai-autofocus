// SPDX-License-Identifier: AGPL-3.0-only
// The matching 1.21 core owns all state and draws after this layer.
// An unmodified GRKit installation has no access to the input or AF.
#include "grkit.h"
#include "grkit_module.h"
void tenaf_layer(const Surface *surface,u32 value) {
    (void)surface;
    (void)value;
}
