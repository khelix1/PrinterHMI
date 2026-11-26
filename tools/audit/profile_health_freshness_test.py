#!/usr/bin/env python3
"""Exercise authoritative printer-health freshness and endpoint reconciliation."""
from pathlib import Path
import argparse
import os
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--source", type=Path, default=root/"main/printer_profile_health.c")
args = parser.parse_args()
fixture = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "moonraker_config_controller.h"
#include "printer_profile_health.h"
static uint32_t generation=1,revisions[4];
uint32_t moonraker_config_connection_revision(int i){return revisions[i];}
static int64_t now=1000000;
static moonraker_profile_t profiles[4]={{.configured=true,.host="a.local",.port=7125},{.configured=true,.host="b.local",.port=7126}};
size_t strlcpy(char*d,const char*s,size_t n){size_t len=strlen(s);if(n)snprintf(d,n,"%s",s);return len;}
uint32_t moonraker_config_generation(void){return generation;}
const moonraker_profile_t *moonraker_config_profile(int i){assert(i>=0&&i<4);return &profiles[i];}
int64_t esp_timer_get_time(void){return now;}
int main(void){
 printer_profile_health_reconcile();
 bool known=true;char state[32];
 assert(!printer_profile_health_get(1,&known)&&!known);
 printer_profile_health_set_live_state(1,true,true,"printing",NULL);
 assert(printer_profile_health_get(1,&known)&&known);
 assert(printer_profile_health_live_state_fresh(1,5000000));
 assert(printer_profile_health_get_live_state(1,state,sizeof(state))&&!strcmp(state,"printing"));
 now+=5000001;assert(!printer_profile_health_live_state_fresh(1,5000000));
 /* Demo ticks and other authoritative live publishers refresh their timestamp. */
 printer_profile_health_set_live_state(1,true,true,"paused",NULL);
 assert(printer_profile_health_live_state_fresh(1,5000000));
 generation++;printer_profile_health_reconcile();
 assert(printer_profile_health_get(1,&known)&&known);
 assert(printer_profile_health_live_state_fresh(1,5000000));
 printer_profile_health_set(1,true,false);
 assert(!printer_profile_health_live_state_fresh(1,5000000));
 assert(!printer_profile_health_get_live_state(1,state,sizeof(state)));
 printer_profile_health_set_live_state(1,false,true,"printing",NULL);
 assert(!printer_profile_health_get(1,&known)&&!known);
 assert(!printer_profile_health_live_state_fresh(1,5000000));
 printer_profile_health_view_t view;
 assert(printer_profile_health_report_live_state(1,revisions[1],true,"printing","folder/job.gcode"));
 printer_profile_health_view(1,5000000,&view);
 assert(view.known&&view.online&&view.fresh&&!strcmp(view.state,"printing")&&!strcmp(view.file,"folder/job.gcode"));
 assert(!printer_profile_health_report_live_state(1,revisions[1],true,"paused","/folder/job.gcode"));
 printer_profile_health_view(1,5000000,&view);
 assert(!strcmp(view.state,"paused")&&!strcmp(view.file,"/folder/job.gcode"));
 assert(printer_profile_health_report_live_state(1,revisions[1],true,"printing","other/job.gcode"));
 printer_profile_health_view(1,5000000,&view);
 assert(!strcmp(view.file,"other/job.gcode"));
 /* Background misses keep the original successful timestamp, not a new one. */
 printer_profile_health_report_live_state(1,revisions[1],true,"printing","folder/job.gcode");
 now+=5000001;printer_profile_health_report_live_state(1,revisions[1],false,NULL,NULL);
 assert(printer_profile_health_get(1,&known)&&known);
 assert(!printer_profile_health_live_state_fresh(1,5000000));
 printer_profile_health_view(1,5000000,&view);
 assert(view.online&&!view.fresh&&!strcmp(view.file,"folder/job.gcode"));
 printer_profile_health_report_live_state(1,revisions[1],false,NULL,NULL);
 assert(!printer_profile_health_get(1,&known)&&known);
 printer_profile_health_report_live_state(1,revisions[1],true,"standby","folder/job.gcode");
 assert(printer_profile_health_live_state_fresh(1,5000000));
 profiles[1].port++; /* Inactive edit does not change active generation. */
 assert(!printer_profile_health_get(1,&known)&&!known);
 assert(!printer_profile_health_live_state_fresh(1,5000000));
 assert(!printer_profile_health_get_live_state(1,state,sizeof(state))&&!state[0]);
 (void)printer_profile_health_take_next_index();
 assert(!printer_profile_health_get(1,&known)&&!known);
 assert(!printer_profile_health_live_state_fresh(1,5000000));
 printer_profile_health_report_live_state(1,revisions[1],true,"paused","folder/job.gcode");
 assert(printer_profile_health_get(1,&known)&&known&&printer_profile_health_live_state_fresh(1,5000000));
 revisions[1]++; /* Key or TLS edit with the same host and port. */
 printer_profile_health_reconcile();
 assert(!printer_profile_health_report_live_state(1,revisions[1]-1,true,"printing","stale.gcode"));
 printer_profile_health_view(1,5000000,&view);
 assert(!view.known&&!view.online&&!view.file[0]);
 assert(!printer_profile_health_get(1,&known)&&!known);
 assert(!printer_profile_health_live_state_fresh(1,5000000));
 assert(!printer_profile_health_get_live_state(1,state,sizeof(state))&&!state[0]);
 printer_profile_health_set_verifying(1);
 assert(!printer_profile_health_get(1,&known)&&!known);
 assert(printer_profile_health_get_live_state(1,state,sizeof(state))&&!strcmp(state,"startup"));
 printer_profile_health_set_live_state(1,true,false,"shutdown",NULL);
 assert(!printer_profile_health_get(1,&known)&&known);
 assert(printer_profile_health_get_live_state(1,state,sizeof(state))&&!strcmp(state,"shutdown"));
 assert(!printer_profile_health_live_state_fresh(1,5000000));
 puts("PASS: authoritative/demo freshness, explicit offline/unknown clearing, preserved endpoint health and background failure hysteresis");
}
'''
with tempfile.TemporaryDirectory(prefix="health-freshness-") as directory:
    tmp = Path(directory)
    (tmp/"esp_log.h").write_text('#pragma once\n#include <stdio.h>\n#define ESP_LOGI(tag,...) do{(void)(tag);if(0)printf(__VA_ARGS__);}while(0)\n#define ESP_LOGW ESP_LOGI\n')
    (tmp/"esp_timer.h").write_text('#pragma once\n#include <stdint.h>\nint64_t esp_timer_get_time(void);\n')
    (tmp/"freertos").mkdir()
    (tmp/"freertos/FreeRTOS.h").write_text(
        '#include <assert.h>\ntypedef int portMUX_TYPE;\n#define portMUX_INITIALIZER_UNLOCKED 0\n'
        '#define portENTER_CRITICAL(p) do { assert(!*(p)); *(p)=1; } while(0)\n'
        '#define portEXIT_CRITICAL(p) do { assert(*(p)); *(p)=0; } while(0)\n')
    # Expose the same bounded copy declaration that ESP-IDF supplies.
    (tmp/"compat.h").write_text('#include <stddef.h>\nsize_t strlcpy(char*,const char*,size_t);\n')
    (tmp/"test.c").write_text(fixture)
    exe = tmp/"test"
    subprocess.run(["cc", "-std=c11", "-D_POSIX_C_SOURCE=200809L", "-O1", "-g",
                    "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-fno-pie", "-no-pie", "-include", str(tmp/"compat.h"),
                    "-I", str(tmp), "-I", str(root/"main"),
                    str(tmp/"test.c"), str(args.source), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True,
                   env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})
