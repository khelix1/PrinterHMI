#include <stdbool.h>
#include "ui_shell.h"
#include "moonraker.h"
#include "printer_simulation.h"
#include "file_print_start.h"
#include "moonraker_config_controller.h"
#include "lvgl.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static bool s_got_ip=true,accept_start,review_visible=true;
static int nav,created,restored,closed,feedback,submitted,unconfirmed;
static bool uncertain_start, fail_timer, fail_task, change_during_setup;
static uint32_t generation=10, completed_request;
static moonraker_state_t live_state={.moonraker_ok=true,.live_data_ok=true,.printer_state="standby",.print_job_revision=7};
static void (*worker)(void *);
static void *worker_arg;
struct lv_timer_t { void (*poll)(lv_timer_t *); };
static lv_timer_t timer;

const char *moonraker_config_host(void){return "test.invalid";}
int moonraker_config_port(void){return 7125;}
const char *moonraker_config_api_key(void){return "test-key";}
uint32_t moonraker_config_generation(void){return generation;}
void moonraker_state_snapshot(moonraker_state_t *state){*state=live_state;}

size_t strlcpy(char *out,const char *in,size_t size){
 size_t n=strlen(in);snprintf(out,size,"%s",in);return n;
}
int xTaskCreatePinnedToCore(void(*entry)(void *),const char *name,unsigned stack,
                            void *arg,unsigned priority,void *handle,int core){
 (void)name;(void)stack;(void)priority;(void)handle;(void)core;
 assert(!worker);
 if(fail_task)return 0;
 worker=entry;worker_arg=arg;return 1;
}
lv_timer_t *lv_timer_create(void(*poll)(lv_timer_t *),uint32_t period,void *data){
 assert(period==50&&!data&&!timer.poll);
 if(fail_timer)return NULL;
 timer.poll=poll;return &timer;
}
void lv_timer_delete(lv_timer_t *t){assert(t==&timer&&timer.poll);timer.poll=NULL;}
static void run_worker(void){
 assert(worker);void(*entry)(void *)=worker;worker=NULL;entry(worker_arg);
}
static void poll_result(void){assert(timer.poll);timer.poll(&timer);}
static void close_printer_file_detail_popup(void){++closed;}
static bool ui_files_print_complete(uint32_t request,bool started,bool uncertain,const char *message){
 completed_request=request;
 if(uncertain)++unconfirmed;
 else if(!started){assert(message&&message[0]);++feedback;}
 return started&&review_visible;
}
void ui_shell_set_active_nav(int index){nav=index;}
static void ui_dashboard_create(void){++created;}
static void dashboard_restore_active_profile_preview(void){++restored;}
bool moonraker_start_print_file(const char *host,int port,const char *key,const char *filename,
                               int *code,esp_err_t *error,bool *uncertain,bool(*guard)(void *),void *context){
 if(change_during_setup)++live_state.print_job_revision;
 if(!guard(context))return false;
 *uncertain=uncertain_start;
 assert(!strcmp(filename,"folder/reviewed.gcode"));++submitted;assert(!strcmp(host,"test.invalid") && port==7125 && !strcmp(key,"test-key"));
 *code=accept_start?200:409;*error=ESP_OK;
 return accept_start;
}
#include "dashboard_route.inc"
#include "live_start.inc"
static bool demo;
static unsigned locked,locks;
static moonraker_state_t g_moonraker_state;
static moonraker_filament_state_t *g_moonraker_filament_state;
static moonraker_exclude_state_t *g_moonraker_exclude_state;
static int64_t s_websocket_status_us;
bool demo_mode_enabled(void){return demo;}
static void state_lock(void){assert(!locked);locked=1;++locks;}
static void state_unlock(void){assert(locked);locked=0;}
static int64_t esp_timer_get_time(void){return 1234;}
#include "demo_publish.inc"
int main(void){
 char file[]="folder/reviewed.gcode";
 nav=UI_SHELL_PAGE_FILES;s_got_ip=false;
 assert(!printer_file_detail_start_bridge(file,1,generation,7)&&!worker&&!timer.poll);
 s_got_ip=true;fail_timer=true;
 assert(!printer_file_detail_start_bridge(file,1,generation,7)&&!worker&&!timer.poll);
 fail_timer=false;fail_task=true;
 assert(!printer_file_detail_start_bridge(file,1,generation,7)&&!worker&&!timer.poll);
 fail_task=false;
 assert(printer_file_detail_start_bridge(file,1,generation,7));
 assert(!printer_file_detail_start_bridge(file,2,generation,7));
 poll_result();assert(!completed_request&&!submitted);
 file[0]='X';run_worker();file[0]='f';
 assert(submitted==1&&!completed_request);
 poll_result();assert(completed_request==1&&feedback==1&&nav==UI_SHELL_PAGE_FILES&&!closed);

 accept_start=true;
 assert(printer_file_detail_start_bridge(file,2,generation,7));run_worker();poll_result();
 assert(completed_request==2&&nav==UI_SHELL_PAGE_DASHBOARD&&created==1&&restored==1&&closed==1);
 nav=UI_SHELL_PAGE_FILES;review_visible=false;
 assert(printer_file_detail_start_bridge(file,3,generation,7));run_worker();poll_result();
 assert(completed_request==3&&nav==UI_SHELL_PAGE_FILES&&closed==1);
 review_visible=true;accept_start=false;uncertain_start=true;
 assert(printer_file_detail_start_bridge(file,4,generation,7));run_worker();poll_result();
 assert(completed_request==4&&unconfirmed==1&&feedback==1&&submitted==4);

 assert(printer_file_detail_start_bridge(file,5,generation,7));++generation;run_worker();poll_result();
 assert(completed_request==5&&feedback==2&&submitted==4);
 assert(printer_file_detail_start_bridge(file,6,generation,7));change_during_setup=true;run_worker();poll_result();
 assert(completed_request==6&&feedback==3&&submitted==4&&closed==1);
 g_moonraker_filament_state=calloc(1,sizeof(*g_moonraker_filament_state));g_moonraker_exclude_state=calloc(1,sizeof(*g_moonraker_exclude_state));assert(g_moonraker_filament_state&&g_moonraker_exclude_state);
 moonraker_state_t state={.moonraker_ok=true,.live_data_ok=true,.capabilities={.has_exclude_object=true}};
 moonraker_filament_state_t filament={0};bool excluded[2]={false,false};
 moonraker_state_publish_demo(&state,&filament,excluded);assert(!locks&&!g_moonraker_state.moonraker_ok);
 demo=true;moonraker_state_publish_demo(&state,&filament,excluded);assert(locks==1 && !locked && s_websocket_status_us==1234 && g_moonraker_state.capabilities.has_exclude_object && moonraker_exclude_objects_available());
 moonraker_exclude_state_t *snapshot=calloc(1,sizeof(*snapshot));assert(snapshot);moonraker_exclude_state_snapshot(snapshot);
 assert(snapshot->available && snapshot->object_count==2 && snapshot->bed_bounds_valid && snapshot->objects[0].polygon_count==4 && !strcmp(snapshot->objects[0].name,"part_1") && snapshot->objects[0].current);
 excluded[0]=true;moonraker_state_publish_demo(&state,&filament,excluded);moonraker_exclude_state_snapshot(snapshot);assert(snapshot->objects[0].excluded && snapshot->objects[1].current && !strcmp(snapshot->current_object,"part_2") && moonraker_exclude_objects_available());
 excluded[1]=true;moonraker_state_publish_demo(&state,&filament,excluded);assert(!moonraker_exclude_objects_available());
 excluded[0]=excluded[1]=false;moonraker_state_publish_demo(&state,&filament,excluded);assert(moonraker_exclude_objects_available());
 free(snapshot);free(g_moonraker_filament_state);free(g_moonraker_exclude_state);return 0;
}
