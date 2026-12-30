// SPDX-License-Identifier: AGPL-3.0-only
// Use GRKit's real install planner and GRM linker in its in-memory fake card.
#define main original_suite_main
#include "install_contract.c"
#undef main
#include "tenaf_register.h"

int main(int argc,char **argv) {
    assert(argc==2);
    assert(id_of("TENAF.MODE")==55959817U);
    reset();
    FILE *fp=fopen(argv[1],"rb");
    assert(fp);
    u8 buf[65536];
    size_t n=fread(buf,1,sizeof(buf),fp);
    assert(n && feof(fp));
    fclose(fp);
    add_file(PACKAGE_MODULES_PATH "/TENAF.GRM",buf,(u32)n);
    add_text(PACKAGE_PATH,"TENAF.GRM\n");
    int status=install();
    printf("install %d modules %u settings %u layers %u registration %u\n",status,module_count,setting_total,module_layer_count,tenaf_layer_number());
    fflush(stdout);
    assert(!status && module_count==1 && module_layer_count==1 && setting_total==1);
    assert(tenaf_layer_number()==1 && !module_layers[1] && (module_layers[2]&15)==4);
    assert(module_layers[0]&1);
    expect_setting(0,id_of("TENAF.MODE"),2,5);
    printf("TABLE %u %u %u %u %u\n",SERVICES_CONTROL,SERVICES_CALLER,SERVICES_SIZE,module_words,services_block-ARRAY_AT);
    for(u32 val=0; val<5; ++val) {
        reset();
        add_file(PACKAGE_MODULES_PATH "/TENAF.GRM",buf,(u32)n);
        add_text(PACKAGE_PATH,"TENAF.GRM\n");
        u32 pair[]={id_of("TENAF.MODE"),val};
        save_state(pair,1);
        assert(install()==0 && tenaf_layer_number()==1);
        u32 at=ARRAY_AT+SETTINGS_ENTRY(0)*4;
        assert(state_setting_value(&saved_state,word(at),word(at+4),word(at+8))==val);
    }
    const char *lines[]={"55959817\r\n3\r\n","55959817\r\n4\r\n"};
    for(u32 i=0;i<2;++i) {
        reset();
        add_file(PACKAGE_MODULES_PATH "/TENAF.GRM",buf,(u32)n);
        add_text(PACKAGE_PATH,"TENAF.GRM\n");
        add_text(STATE_PATH,lines[i]);
        assert(install()==0 && tenaf_layer_number()==1);
        u32 at=ARRAY_AT+SETTINGS_ENTRY(0)*4;
        assert(state_setting_value(&saved_state,word(at),word(at+4),word(at+8))==i+3);
    }
    safe_mode=1;
    assert(!tenaf_layer_number());
    safe_mode=0;
    dropped_points|=POINT_FOCUS;
    assert(!tenaf_layer_number());
    reset();
    assert(install()==0 && !tenaf_layer_number());
    printf("Default AF and five saved settings, Safe, missing Focus, missing module OK\n");
    return 0;
}
