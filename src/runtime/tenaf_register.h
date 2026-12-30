// SPDX-License-Identifier: AGPL-3.0-only
// A zero layer number disables the entire extension, including in Safe mode.
static u32 tenaf_layer_number(void) {
    if(safe_mode || (dropped_points&POINT_FOCUS)) return 0;
    for(u32 j=0;j<module_layer_count;++j) {
        u32 k=module_layers[4*j+1];
        if(k<setting_total && setting_values[k]==5 && setting_defaults[k]==2 &&
           (setting_flags[k]&GRM_SETTING_SAVED) && text_equal(setting_names[k],"TENAF.MODE"))
            return j+1U;
    }
    return 0;
}
