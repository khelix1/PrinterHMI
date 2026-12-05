#!/usr/bin/env python3
"""Compile the actual Wi-Fi connect and scan bridges against typed ESP fixtures."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[2]
source=(root/"main/main.c").read_text()
def function(signature):
    start=source.index(signature)
    return source[start:source.index("\n}",start)+2]
production="\n".join(function(name) for name in (
    "static void clear_sensitive_buffer(",
    "static bool connect_selected_wifi(void)",
    "static bool setup_connect_wifi(",
    "static void ui_network_tools_save_wifi_password_only_cb(",
    "static void ui_network_tools_wifi_scan_now(void)\n{"))
scan_start=source.index("static struct {", source.index("/* Only the UI consumes the result"))
production=source[scan_start:source.index("static void ui_network_tools_wifi_scan_now",scan_start)]+production
runtime_start=source.index("        if (exclusive_network) {")
runtime_quiet=source[runtime_start:source.index("        } else {",runtime_start)]+"        }"
production+="\nstatic void runtime_exclusive_tick(bool exclusive_network) {\n"+runtime_quiet+"\n}\n"
fixture=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef int esp_err_t;
typedef void lv_event_t;
#define ESP_OK 0
#define WIFI_IF_STA 0
#define ESP_LOGI(...) ((void)0)
#include "wifi_station_config.h"
#include "wifi_scan_results.h"
#include "async_result_slot.h"
static char ui_network_tools_selected_wifi_ssid[33]="Sermoon WiFi";
static char ui_network_tools_selected_wifi_password[65],ui_network_tools_network_scan_status[192];
static char saved_wifi_ssid[33],saved_wifi_password[65],wifi_status[128],inline_status[192];
static const char input[]="network-secret";
static bool storage_ok,s_wifi_credentials_configured;
static int config_result,connect_result,config_calls,connect_calls,closed,s_retry_num;
static size_t strlcpy(char *out,const char *in,size_t size){size_t n=strlen(in);if(size){size_t take=n<size?n:size-1;memcpy(out,in,take);out[take]=0;}return n;}
static void safe_copy(char *out,size_t n,const char *in){strlcpy(out,in,n);}
static const char *esp_err_to_name(esp_err_t e){return e?"fixture failure":"OK";}
static esp_err_t esp_wifi_disconnect(void){return ESP_OK;}
static esp_err_t esp_wifi_set_config(int interface,wifi_config_t *config){assert(interface==WIFI_IF_STA);assert(!strcmp((char *)config->sta.password,input));config_calls++;return config_result;}
static esp_err_t esp_wifi_connect(void){connect_calls++;return connect_result;}
static bool wifi_credentials_store_save(const char *ssid,const char *password){assert(!strcmp(ssid,"Sermoon WiFi")&&!strcmp(password,input));return storage_ok;}
static void ui_network_tools_wifi_password_copy_owned(char *out,size_t n){strlcpy(out,input,n);}
static void ui_network_tools_wifi_password_set_status(const char *s){strlcpy(inline_status,s,sizeof(inline_status));}
static void ui_network_tools_wifi_scan_set_status(const char *s){(void)s;}
static void ui_network_tools_wifi_scan_close_owned(void){closed++;}

typedef struct { int reserved; } wifi_scan_config_t;
typedef struct { uint8_t ssid[33]; } wifi_ap_record_t;
typedef void (*lv_event_cb_t)(lv_event_t *);
static int scan_start_result, scan_count_result, scan_records_result, clears, releases, renders;
static uint16_t scan_count, rendered_count;
static bool ota_network_quiet, persistent_quiet;
static unsigned websocket_stops;
static void moonraker_live_websocket_stop(void){websocket_stops++;}
static void network_activity_controller_set_persistent_quiet(bool quiet){persistent_quiet=quiet;}
static bool scan_exclusive, busy, timeout, create_fail;
static int starts, delays;
static void (*worker)(void *);
static bool network_activity_controller_request_exclusive(void){assert(!scan_exclusive);return scan_exclusive=!busy;}
static bool network_activity_controller_exclusive_ready(void){return scan_exclusive && !timeout;}
static void network_activity_controller_release_exclusive(void){assert(scan_exclusive);scan_exclusive=false;releases++;}
#define pdMS_TO_TICKS(ms) (ms)
static void vTaskDelay(int ticks){delays+=ticks;}
#define pdPASS 1
static void vTaskDelete(void *handle){assert(!handle);}
static int xTaskCreate(void (*fn)(void *),const char *name,unsigned stack,void *arg,unsigned priority,void *handle){
    assert(name && stack && !arg && priority && !handle);
    if(create_fail)return 0;
    worker=fn; starts++; return pdPASS;
}
static void ui_network_begin_scan(const char *s){assert(!strcmp(s,"SCANNING..."));}
static void ui_network_set_scan_status(const char *s){strlcpy(inline_status,s,sizeof(inline_status));}
static void ui_network_tools_wifi_ssid_selected_cb(lv_event_t *e){(void)e;}
static void ui_network_render_scan_results(const wifi_ap_record_t *aps,uint16_t count,unsigned total,lv_event_cb_t cb)
{
    assert(!scan_exclusive && cb == ui_network_tools_wifi_ssid_selected_cb);
    assert(total == scan_count && (!!aps == !!count));
    rendered_count = count;
    renders++;
}
static esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *cfg,bool block){assert(cfg && block);return scan_start_result;}
static esp_err_t esp_wifi_scan_get_ap_num(uint16_t *count){*count=scan_count;return scan_count_result;}
static esp_err_t esp_wifi_scan_get_ap_records(uint16_t *count,wifi_ap_record_t *aps)
{
    assert(*count == 8 && aps);
    return scan_records_result;
}
static esp_err_t esp_wifi_clear_ap_list(void){assert(scan_exclusive);clears++;return ESP_OK;}
'''
tests=r'''
static void finish_scan(void){assert(worker);worker(NULL);worker=NULL;wifi_scan_poll();}
int main(void){
 storage_ok=false;ui_network_tools_save_wifi_password_only_cb(NULL);
 assert(!config_calls&&!connect_calls&&!closed&&strstr(inline_status,"Could not save")&&!ui_network_tools_selected_wifi_password[0]);
 storage_ok=true;config_result=1;ui_network_tools_save_wifi_password_only_cb(NULL);
 assert(config_calls==1&&!connect_calls&&!closed&&strstr(inline_status,"applying WiFi configuration")&&!ui_network_tools_selected_wifi_password[0]);
 assert(strstr(wifi_status,"configuration failed"));
 config_result=0;connect_result=1;ui_network_tools_save_wifi_password_only_cb(NULL);
 assert(config_calls==2&&connect_calls==1&&!closed&&strstr(inline_status,"starting WiFi")&&!ui_network_tools_selected_wifi_password[0]);
 assert(strstr(wifi_status,"could not start"));
 connect_result=0;ui_network_tools_save_wifi_password_only_cb(NULL);
 assert(config_calls==3&&connect_calls==2&&closed==1&&!ui_network_tools_selected_wifi_password[0]);
 assert(!strcmp(saved_wifi_ssid,"Sermoon WiFi")&&!strcmp(saved_wifi_password,input));
 ui_network_tools_selected_wifi_ssid[0]=0;assert(!connect_selected_wifi()&&config_calls==3);
 ui_network_tools_selected_wifi_ssid[0]='S';
 assert(setup_connect_wifi("Sermoon WiFi",input));assert(config_calls==4&&connect_calls==3);
 char too_long[34];memset(too_long,'s',33);too_long[33]=0;
 assert(!setup_connect_wifi(too_long,input)&&config_calls==4);
 puts("PASS: actual WiFi bridge retains editor on storage/config/start failures, closes on accepted request and clears temporary credentials");

 runtime_exclusive_tick(true);assert(persistent_quiet&&websocket_stops==1);
 persistent_quiet=false; /* release followed by another request before the next tick */
 runtime_exclusive_tick(true);assert(persistent_quiet&&websocket_stops==1);
 scan_start_result=1;ui_network_tools_wifi_scan_now();finish_scan();
 assert(releases==1&&!clears&&!renders&&strstr(inline_status,"SCAN FAILED"));
 scan_start_result=0;scan_count_result=1;ui_network_tools_wifi_scan_now();finish_scan();
 assert(releases==2&&clears==1&&!renders&&strstr(inline_status,"COUNT FAILED"));
 scan_count_result=0;ui_network_tools_wifi_scan_now();finish_scan();
 assert(releases==3&&clears==2&&renders==1&&!rendered_count);
 scan_count=10;scan_records_result=1;ui_network_tools_wifi_scan_now();finish_scan();
 assert(releases==4&&clears==3&&renders==1&&strstr(inline_status,"RESULT FAILED"));
 scan_records_result=0;ui_network_tools_wifi_scan_now();finish_scan();
 assert(releases==5&&clears==3&&renders==2&&rendered_count==8&&!scan_exclusive);
 busy=true;ui_network_tools_wifi_scan_now();assert(!worker&&strstr(inline_status,"BUSY"));busy=false;
 create_fail=true;ui_network_tools_wifi_scan_now();assert(!worker&&!scan_exclusive&&strstr(inline_status,"Could not start"));
 create_fail=false;timeout=true;ui_network_tools_wifi_scan_now();assert(!delays);
 ui_network_tools_wifi_scan_now();assert(starts==6);finish_scan();
 assert(delays==20000&&!scan_exclusive&&strstr(inline_status,"TIMEOUT"));timeout=false;
 ui_network_tools_wifi_scan_now();wifi_scan_leave_page();finish_scan();
 assert(renders==2 && !scan_exclusive && !strcmp(ui_network_tools_network_scan_status,"Ready to scan"));
 ui_network_tools_wifi_scan_now();worker(NULL);worker=NULL;wifi_scan_leave_page();wifi_scan_poll();
 assert(renders==2 && !scan_exclusive);
 ui_network_tools_wifi_scan_now();finish_scan();assert(renders==3);
 puts("PASS: deferred scan, duplicate taps, busy/launch/timeout retry and stale completion after navigation");
 puts("PASS: scan frees retained records on empty/count/read failures and releases network exclusivity for retry");
}
'''
with tempfile.TemporaryDirectory(prefix="wifi-connect-") as directory:
    (Path(directory)/"esp_wifi.h").write_text('#pragma once\ntypedef struct {struct {unsigned char ssid[32],password[64];} sta;} wifi_config_t;\n')
    src=Path(directory)/"test.c";src.write_text(fixture+production+tests)
    executable=Path(directory)/"test"
    subprocess.run(["cc","-std=c11","-D_POSIX_C_SOURCE=200809L","-I",str(Path(directory)),"-I",str(root/"main"),"-O2","-Wall","-Wextra","-Werror",str(src),"-o",str(executable)],check=True)
    subprocess.run([str(executable)],check=True)
