#!/usr/bin/env python3
"""Test actual device/motion/endstop controllers under malformed and stale updates."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
cjson = root / 'tools/theme-maker/linux/native/vendor/cjson'
headers = {
    'esp_heap_caps.h': '#pragma once\n#include <stdlib.h>\n#define MALLOC_CAP_SPIRAM 1\n#define MALLOC_CAP_INTERNAL 2\n#define MALLOC_CAP_8BIT 4\n#define heap_caps_calloc(n,s,c) calloc(n,s)\n',
    'esp_log.h': '#pragma once\n#include <stdio.h>\n#define ESP_LOGI(tag,...) do{(void)(tag);if(0)printf(__VA_ARGS__);}while(0)\n#define ESP_LOGW ESP_LOGI\n#define ESP_LOGE ESP_LOGI\n',
    'esp_timer.h': '#pragma once\n#include <stdint.h>\nint64_t esp_timer_get_time(void);\n',
    'freertos/FreeRTOS.h': '#pragma once\ntypedef int portMUX_TYPE;\n#define portMUX_INITIALIZER_UNLOCKED 0\nvoid test_enter(void);\nvoid test_exit(void);\n#define portENTER_CRITICAL(lock) ((void)(lock),test_enter())\n#define portEXIT_CRITICAL(lock) ((void)(lock),test_exit())\n',
}
fixture = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cJSON.h"
#include "device_catalog_controller.h"
#include "motion_diagnostics_controller.h"
#include "endstop_status_controller.h"
static unsigned depth,swap_after_unlock;
static cJSON *replacement;
static int64_t now;
uint32_t moonraker_config_generation(void){return 9;}
int64_t esp_timer_get_time(void){return now;}
void test_enter(void){assert(!depth);depth++;}
void test_exit(void){assert(depth==1);depth=0;if(swap_after_unlock&&!--swap_after_unlock)device_catalog_controller_update_from_objects(replacement);}
static cJSON *parse(const char *text){cJSON *r=cJSON_Parse(text);assert(r);return r;}
static void check_catalog_readings(void)
{
 const char *fields;
 assert(!device_catalog_controller_subscription_fields("extruder3",&fields));
 assert(device_catalog_controller_subscription_fields("extruder4",&fields) && strstr(fields,"target"));
 assert(!device_catalog_controller_has_live_value_source("extruder_stepper feeder"));
 cJSON *catalog=parse("[\"heater_bed\",\"extruder4\",\"fan_generic exhaust\",\"tmc2209 stepper_y\",\"extruder_stepper feeder\"]");
 device_catalog_controller_update_from_objects(catalog);
 cJSON_Delete(catalog);
 cJSON *status=parse("{\"heater_bed\":{\"temperature\":65,\"target\":65}}");
 assert(!device_catalog_controller_merge_status(status));
 cJSON_Delete(status);
 status=parse("{\"extruder4\":{\"target\":0},\"fan_generic exhaust\":{\"rpm\":1250},\"tmc2209 stepper_y\":{\"hold_current\":0.35}}");
 assert(device_catalog_controller_merge_status(status));
 cJSON_Delete(status);
 for(size_t i=0;i<5;i++){
  device_descriptor_t item;
  assert(device_catalog_controller_get(i,&item));
  if(!strcmp(item.object_name,"heater_bed"))assert(!item.live_value_valid);
  else if(!strcmp(item.object_name,"extruder_stepper feeder"))assert(item.kind==DEVICE_KIND_MOTION && !item.controllable);
  else {
   assert(item.live_value_valid);
   if(!strcmp(item.object_name,"extruder4"))assert(!strcmp(item.live_value,"TARGET 0.0 C"));
   else if(!strcmp(item.object_name,"fan_generic exhaust"))assert(!strcmp(item.live_value,"1250 RPM"));
   else assert(!strcmp(item.live_value,"HOLD 0.35 A"));
  }
 }
}
static void check_fan_updates(void)
{
 cJSON *catalog=parse("[\"fan_generic exhaust\"]");
 device_catalog_controller_update_from_objects(catalog);cJSON_Delete(catalog);
 const double speeds[]={0.004,0.004,0.005,0,1};
 const char *expected[]={"<1%","<1%  120 RPM","1%","0%","100%"};
 for(size_t i=0;i<sizeof(speeds)/sizeof(speeds[0]);i++){
  cJSON *status=cJSON_CreateObject();
  cJSON *fan=cJSON_AddObjectToObject(status,"fan_generic exhaust");
  cJSON_AddNumberToObject(fan,"speed",speeds[i]);
  if(i==1)cJSON_AddNumberToObject(fan,"rpm",120);
  assert(device_catalog_controller_merge_status(status));cJSON_Delete(status);
  device_descriptor_t item;assert(device_catalog_controller_get(0,&item));
  assert(item.live_value_valid && !strcmp(item.live_value,expected[i]));
 }
}
static void check_output_updates(void)
{
 const char *names[]={"output_pin case_led","output_pin aux","pwm_tool spindle","servo arm"};
 for(size_t i=0;i<sizeof(names)/sizeof(names[0]);i++){
  cJSON *catalog=cJSON_CreateArray();cJSON_AddItemToArray(catalog,cJSON_CreateString(names[i]));
  device_catalog_controller_update_from_objects(catalog);cJSON_Delete(catalog);
  const char *updates[]={"{\"value\":0.5}","{\"other\":0}","{\"value\":null}","{\"value\":0}",
                         "{\"value\":1e999}","{\"value\":1}","{\"value\":2}",
                         "{\"value\":0.004}","{\"value\":0.005}","{\"value\":0}"};
  const char *expected[]={"50%","50%",NULL,"0%",NULL,"100%",i==0?NULL:"2.00","<1%","1%","0%"};
  assert(sizeof(updates)==sizeof(expected));
  for(size_t j=0;j<sizeof(updates)/sizeof(updates[0]);j++){
   cJSON *status=cJSON_CreateObject();cJSON_AddItemToObject(status,names[i],parse(updates[j]));
   assert(device_catalog_controller_merge_status(status)==(j!=1));cJSON_Delete(status);
   device_descriptor_t item;assert(device_catalog_controller_get(0,&item));
   assert(item.live_value_valid==(expected[j]!=NULL));
   assert(!strcmp(item.live_value,expected[j]?expected[j]:""));
  }
 }
}
static cJSON *response(double id){cJSON *r=cJSON_CreateObject();assert(r);cJSON *n=cJSON_AddNumberToObject(r,"id",0);assert(n);n->valuedouble=id;cJSON *result=cJSON_AddObjectToObject(r,"result");assert(result&&cJSON_AddStringToObject(result,"x","TRIGGERED"));return r;}
int main(void){
 assert(device_catalog_controller_init()&&motion_diagnostics_controller_init());
 check_catalog_readings();
 check_fan_updates();
 check_output_updates();
 replacement=parse("[\"temperature_sensor chamber\"]");device_catalog_controller_update_from_objects(replacement);
 cJSON *status=parse("{\"temperature_sensor chamber\":{\"temperature\":42.5}}");
 assert(device_catalog_controller_merge_status(status));device_descriptor_t device;assert(device_catalog_controller_get(0,&device)&&device.live_value_valid&&strstr(device.live_value,"42.5"));
 device_catalog_status_t before,after;device_catalog_controller_status(&before);
 uint32_t sampled=0;swap_after_unlock=1;
 assert(device_catalog_controller_get_with_generation(0,&device,&sampled)&&
        sampled==before.generation&&device.live_value_valid);
 device_catalog_controller_status(&after);assert(after.generation!=sampled);
 assert(device_catalog_controller_get_with_generation(0,&device,&sampled)&&
        sampled==after.generation&&!device.live_value_valid);
 device_catalog_controller_update_from_objects(replacement);swap_after_unlock=2;
 assert(!device_catalog_controller_merge_status(status));assert(!swap_after_unlock);
 assert(device_catalog_controller_get(0,&device)&&!device.live_value_valid); /* Rebuilt catalog did not inherit old data. */
 assert(device_catalog_controller_merge_status(status));cJSON_Delete(status);
 status=parse("{\"temperature_sensor chamber\":{\"temperature\":1e999}}");
 assert(device_catalog_controller_merge_status(status));assert(device_catalog_controller_get(0,&device)&&!device.live_value_valid&&!device.live_value[0]);cJSON_Delete(status);
 status=parse("{\"temperature_sensor chamber\":{\"temperature\":0}}");
 assert(device_catalog_controller_merge_status(status));cJSON_Delete(status);
 status=parse("{\"temperature_sensor chamber\":{\"measured_min_temp\":-10}}");
 assert(!device_catalog_controller_merge_status(status));cJSON_Delete(status);
 assert(device_catalog_controller_get(0,&device)&&device.live_value_valid&&!strcmp(device.live_value,"0.0 C"));
 status=parse("{\"temperature_sensor chamber\":{\"temperature\":null}}");
 assert(device_catalog_controller_merge_status(status));cJSON_Delete(status);
 assert(device_catalog_controller_get(0,&device)&&!device.live_value_valid);
 cJSON *objects=parse("[\"tmc2209 stepper_x\"]");motion_diagnostics_controller_update_objects(objects);cJSON_Delete(objects);
 status=parse("{\"tmc2209 stepper_x\":{\"drv_status\":{\"ot\":1e999}}}");
 assert(motion_diagnostics_controller_merge_status(status));cJSON_Delete(status);
 motion_diagnostics_snapshot_t motion;motion_diagnostics_controller_snapshot(&motion);
 assert(motion.driver_count==1&&motion.drivers[0].status_valid&&motion.drivers[0].status_incomplete&&!motion.drivers[0].fault);
 status=parse("{\"tmc2209 stepper_x\":{\"run_current\":0.8,\"temperature\":-999,\"drv_status\":{\"ot\":true,\"s2ga\":\"unknown\",\"otpw\":0}}}");
 assert(motion_diagnostics_controller_merge_status(status));cJSON_Delete(status);
 objects=parse("[\"tmc2209 stepper_y\",\"tmc2209 stepper_x\",\"tmc2209 stepper_x\",\"tmc2209 bad\\nname\"]");
 motion_diagnostics_controller_update_objects(objects);cJSON_Delete(objects);
 motion_diagnostics_controller_snapshot(&motion);
 assert(motion.driver_count==2&&motion.drivers_truncated&&!strcmp(motion.drivers[0].name,"tmc2209 stepper_y"));
 assert(!motion.drivers[0].status_valid&&motion.drivers[1].fault&&motion.drivers[1].status_incomplete);
 assert(motion.drivers[1].run_valid&&!motion.drivers[1].temperature_valid);
 objects=parse("[\"tmc2209 stepper_y\"]");motion_diagnostics_controller_update_objects(objects);cJSON_Delete(objects);
 objects=parse("[\"tmc2209 stepper_x\",\"tmc2209 stepper_y\"]");motion_diagnostics_controller_update_objects(objects);cJSON_Delete(objects);
 motion_diagnostics_controller_snapshot(&motion);
 assert(motion.driver_count==2&&!motion.drivers[0].status_valid&&!motion.drivers[0].run_valid);
 endstop_status_snapshot_t stops;uint32_t id=endstop_status_controller_begin(9);
 double invalid[]={id+0.5,NAN,INFINITY,-INFINITY,(double)ENDSTOP_REQUEST_FIRST-1,2147483648.0};
 for(unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);i++){
  cJSON *r=response(invalid[i]);assert(!endstop_status_controller_merge(r,9));cJSON_Delete(r);
  endstop_status_controller_snapshot(&stops);assert(stops.waiting&&!stops.valid&&stops.request_id==id);
 }
 cJSON *r=response(id);assert(endstop_status_controller_merge(r,10));endstop_status_controller_snapshot(&stops);assert(stops.waiting&&!stops.valid);
 assert(endstop_status_controller_merge(r,9));endstop_status_controller_snapshot(&stops);assert(!stops.waiting&&stops.valid&&stops.count==1&&stops.items[0].triggered);
 uint32_t next=endstop_status_controller_begin(9);assert(next!=id&&endstop_status_controller_merge(r,9));cJSON_Delete(r);
 endstop_status_controller_failed(id,9,"Old send failure");
 endstop_status_controller_snapshot(&stops);assert(stops.waiting&&stops.request_id==next&&stops.valid&&stops.items[0].triggered);
 now=ENDSTOP_QUERY_TIMEOUT_US;r=response(next);
 cJSON_ReplaceItemInObjectCaseSensitive(cJSON_GetObjectItemCaseSensitive(r,"result"),"x",cJSON_CreateString("open"));
 assert(endstop_status_controller_merge(r,9));cJSON_Delete(r);
 endstop_status_controller_snapshot(&stops);assert(!stops.waiting&&stops.valid&&stops.items[0].triggered&&strstr(stops.error,"timed out"));
 next=endstop_status_controller_begin(9);r=response(next);
 cJSON_ReplaceItemInObjectCaseSensitive(cJSON_GetObjectItemCaseSensitive(r,"result"),"x",cJSON_CreateString("unknown"));
 assert(endstop_status_controller_merge(r,9));cJSON_Delete(r);
 endstop_status_controller_snapshot(&stops);assert(stops.valid&&stops.items[0].triggered&&strstr(stops.error,"No valid"));
 const char *errors[] = {"", "  \t", "Printer is offline"};
 for(size_t i=0;i<3;i++){
  next=endstop_status_controller_begin(9);r=response(next);
  cJSON *error=cJSON_AddObjectToObject(r,"error");cJSON_AddStringToObject(error,"message",errors[i]);
  assert(endstop_status_controller_merge(r,9));cJSON_Delete(r);
  endstop_status_controller_snapshot(&stops);
  assert(stops.valid && !stops.waiting && stops.count==1 && stops.items[0].triggered);
  assert(strstr(stops.error,i<2?"Endstop query failed":"Printer is offline"));
 }
 next=endstop_status_controller_begin(9);r=response(next);
 cJSON *values=cJSON_GetObjectItemCaseSensitive(r,"result");
 cJSON_AddStringToObject(values,"x","TRIGGERED");cJSON_AddStringToObject(values,"y","open");
 assert(endstop_status_controller_merge(r,9));cJSON_Delete(r);
 endstop_status_controller_snapshot(&stops);assert(stops.count==2 && !stops.error[0] && !stops.truncated);
 next=endstop_status_controller_begin(9);r=response(next);
 cJSON_AddStringToObject(cJSON_GetObjectItemCaseSensitive(r,"result"),"x","open");
 assert(endstop_status_controller_merge(r,9));cJSON_Delete(r);
 endstop_status_controller_snapshot(&stops);
 assert(stops.count==2 && stops.items[0].triggered && strstr(stops.error,"Conflicting readings for x"));
 next=endstop_status_controller_begin(10);endstop_status_controller_snapshot(&stops);assert(stops.waiting&&!stops.valid&&!stops.count);
 now+=ENDSTOP_QUERY_TIMEOUT_US;endstop_status_controller_snapshot(&stops);assert(!stops.waiting&&!stops.valid&&strstr(stops.error,"timed out"));
 cJSON *catalog=cJSON_CreateArray();
 char prefix[DEVICE_CATALOG_OBJECT_NAME_MAX],overlong[DEVICE_CATALOG_OBJECT_NAME_MAX+1];
 memset(prefix,'a',sizeof(prefix));memcpy(prefix,"fan_generic ",12);prefix[sizeof(prefix)-1]=0;
 snprintf(overlong,sizeof(overlong),"%sx",prefix);
 cJSON_AddItemToArray(catalog,cJSON_CreateString(overlong));
 cJSON_AddItemToArray(catalog,cJSON_CreateString(prefix));
 cJSON_AddItemToArray(catalog,cJSON_CreateString("fan_generic bad\nname"));
 for(unsigned i=0;i<DEVICE_CATALOG_MAX_DEVICES;i++){
  char name[48];snprintf(name,sizeof(name),"temperature_sensor chamber_%u",i);
  cJSON_AddItemToArray(catalog,cJSON_CreateString(name));
 }
 cJSON_AddItemToArray(catalog,cJSON_CreateString("auxiliary"));
 device_catalog_controller_update_from_objects(catalog);cJSON_Delete(catalog);
 device_catalog_controller_status(&after);
 assert(after.truncated && after.total_object_count==DEVICE_CATALOG_MAX_DEVICES+4);
 assert(after.stored_count==DEVICE_CATALOG_MAX_DEVICES && after.kind_count[DEVICE_KIND_AIR]==1);
 assert(after.kind_count[DEVICE_KIND_SENSOR]==DEVICE_CATALOG_MAX_DEVICES-1 && !after.kind_count[DEVICE_KIND_OTHER]);
 assert(device_catalog_controller_get(0,&device) && !strcmp(device.object_name,prefix));
 cJSON_Delete(replacement);assert(!depth);
 puts("PASS: device catalog replacement race, non-finite readings/driver flags, fractional/non-finite endstop IDs, stale owners/responses and timeout handling");
}
'''
with tempfile.TemporaryDirectory(prefix='device-live-') as directory:
    p = Path(directory)
    for name, content in headers.items():
        path = p / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content)
    (p / 'test.c').write_text(fixture)
    subprocess.run(['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined,float-cast-overflow', '-fno-pie', '-no-pie',
                    '-I', str(p), '-I', str(root / 'main'), '-I', str(cjson), str(p / 'test.c'),
                    *[str(root / 'main' / name) for name in ['device_catalog_controller.c', 'motion_diagnostics_controller.c', 'endstop_status_controller.c']],
                    str(cjson / 'cJSON.c'), '-lm', '-o', str(p / 'test')], check=True)
    subprocess.run([str(p / 'test')], check=True,
                   env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'})
