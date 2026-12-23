#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "files_page_controller.c"
static bool in_worker,success=true,detail,embedded,task_fail,body_fail,index_fail,notification;
static unsigned allocations,frees,http_calls,delays,rendered,preview_begin,cleared,parses,refreshes;
static bool empty_list,invalid_list;
static int failure_code;
static uint32_t generation=1;
static lv_obj_t *page=(void*)1;
static char status[160],last_path[160],notice[48];
static int32_t scroll_y;
static unsigned scroll_restores;
static unsigned retry_previews, retry_missing;
static ui_files_action_cb_t close_cb;
static unsigned folder_rows;
static char folder_paths[64][160];
static void (*worker_fn)(void*);
static void *worker_arg,*result;
void *heap_caps_malloc(size_t n,uint32_t c){(void)c;if((body_fail && n==FILES_PAGE_LIST_CAPACITY) || (index_fail && n==FILES_PAGE_ENTRY_CAPACITY*sizeof(printer_file_entry_t)))return NULL;allocations++;return malloc(n);}
void *heap_caps_calloc(size_t n,size_t size,uint32_t c){void *p=heap_caps_malloc(n*size,c);if(p)memset(p,0,n*size);return p;}
void heap_caps_free(void *p){if(p){frees++;free(p);}}
size_t strlcpy(char *d,const char *s,size_t n){size_t len=strlen(s);if(n)snprintf(d,n,"%s",s);return len;}
size_t strlcat(char *d,const char *s,size_t n){size_t used=strlen(d);if(used<n)strlcpy(d+used,s,n-used);return used+strlen(s);}
uint32_t moonraker_config_generation(void){return generation;}
const char *esp_err_to_name(esp_err_t e){(void)e;return "TIMEOUT";}
QueueHandle_t xQueueCreate(unsigned count,size_t size){assert(count==1 && size==sizeof(result));return &result;}
int xQueueReceive(QueueHandle_t q,void *p,unsigned ticks){assert(q==&result && ticks==0);if(!result)return 0;*(void**)p=result;result=NULL;return pdPASS;}
int xQueueSend(QueueHandle_t q,const void *p,unsigned ticks){assert(in_worker && q==&result && ticks==portMAX_DELAY && !result);result=*(void*const*)p;return pdPASS;}
int xTaskCreatePinnedToCoreWithCaps(void (*fn)(void*),const char *name,unsigned stack,void *arg,unsigned priority,TaskHandle_t *task,int core,unsigned caps){(void)name;(void)stack;(void)priority;(void)task;(void)core;(void)caps;assert(!in_worker && !worker_arg);if(task_fail)return 0;worker_fn=fn;worker_arg=arg;return pdPASS;}
void vTaskDelete(void *t){assert(in_worker && !t);}
void vTaskDelay(unsigned ticks){assert(in_worker);delays+=ticks;}
bool moonraker_fetch_file_list(const char *h,int port,const char *key,char *body,size_t n,int *code,esp_err_t *e){assert(in_worker && port==7125 && strcmp(key,"key")==0);http_calls++;*code=success?200:failure_code;*e=success?ESP_OK:ESP_FAIL;snprintf(body,n,"%s",h);return success;}
void ui_files_set_status(const char *s){assert(!in_worker);snprintf(status,sizeof(status),"%s",s);}
void ui_files_set_refresh_notice(const char *s){assert(!in_worker);snprintf(notice,sizeof(notice),"%s",s);}
int32_t ui_files_list_scroll_y(void){return scroll_y;}
void ui_files_restore_list_scroll(int32_t y){scroll_restores++;scroll_y=y;}
lv_obj_t *ui_files_get_popup(void){assert(!in_worker);return page;}
bool moonraker_live_websocket_file_change_pending(void){return notification;}
bool moonraker_live_websocket_take_file_change(void){bool value=notification;notification=false;return value;}
void ui_files_refresh(void){assert(!in_worker);refreshes++;}
bool ui_files_can_refresh_rows(void){assert(!in_worker);return !detail||embedded;}
void files_row_preview_suspend(void){assert(!in_worker);}
void files_row_preview_retry_failed(void){assert(!in_worker);retry_previews++;}
void ui_files_retry_missing_previews(void){assert(!in_worker);retry_missing++;}
void ui_files_set_close_callback(ui_files_action_cb_t cb){assert(!in_worker&&cb==files_page_closed);close_cb=cb;}
void ui_files_set_browser_callbacks(ui_files_search_cb_t a,ui_files_action_cb_t b,ui_files_folder_cb_t c,ui_files_action_cb_t d){(void)a;(void)b;(void)c;(void)d;assert(!in_worker);}
void ui_files_set_file_thumbnail(const char *p,const lv_image_dsc_t *i){(void)p;(void)i;assert(!in_worker);}
void ui_files_clear_rows(void){assert(!in_worker);cleared++;folder_rows=0;scroll_y=0;}
void ui_files_set_breadcrumb(const char *s){(void)s;assert(!in_worker);}
void ui_files_set_sort_text(const char *s){(void)s;assert(!in_worker);}
void ui_files_set_search_text(const char *s){(void)s;assert(!in_worker);}
void ui_files_add_file_entry(const char *p,double size,double modified,int y){(void)size;(void)modified;(void)y;assert(!in_worker);rendered++;snprintf(last_path,sizeof(last_path),"%s",p);}
void ui_files_add_folder_button(const char *n,const char *p,int y){(void)n;(void)y;assert(!in_worker&&folder_rows<64);snprintf(folder_paths[folder_rows++],160,"%s",p);}
int32_t ui_theme_density_metric(int32_t a,int32_t b,int32_t c){(void)b;(void)c;return a;}
void files_row_preview_begin(const char *h,int p,const char *k,bool sd,const printer_file_entry_t *entries,size_t count,files_row_preview_ready_cb_t cb){(void)h;(void)p;(void)k;(void)sd;(void)cb;assert(!in_worker&&entries&&count<=64);preview_begin++;}
int printer_files_parse_entries(const char *body,printer_file_entry_t *entries,size_t capacity){assert(in_worker && capacity);parses++;if(invalid_list)return -1;if(empty_list)return 0;
 if (!strncmp(body,"reorder-",8)) {
    bool reversed = !strcmp(body,"reorder-b");
    snprintf(entries[0].path,sizeof(entries[0].path),"%s.gcode",reversed?"beta":"alpha");
    snprintf(entries[1].path,sizeof(entries[1].path),"%s.gcode",reversed?"alpha":"beta");
    return 2;
 }
 snprintf(entries[0].path,sizeof(entries[0].path),"%s.gcode",body);return 1;}
static void run_worker(void){assert(worker_arg);void *arg=worker_arg;worker_arg=NULL;in_worker=true;worker_fn(arg);in_worker=false;}
static void poll(void){assert(s_load_timer);files_load_poll(s_load_timer);}
static void load(const char *host){files_page_controller_reload(true,true,true,host,7125,"key");}
int main(void){
 lv_init();
 load("offline");
 assert(http_calls==0 && delays==0 && s_load_busy && worker_arg && s_load_timer);
 success=false;run_worker();
 assert(http_calls==3 && delays==360 && rendered==0 && result && s_load_busy);
 poll();
 assert(!s_load_busy && !s_load_timer && !result && strstr(status,"did not complete"));
 failure_code=401;load("unauthorized");run_worker();poll();
 assert(http_calls==4 && delays==360 && !rendered && strstr(status,"Access denied"));
 failure_code=0;
 success=true;load("hidden");run_worker();page=NULL;poll();assert(!rendered && !preview_begin);page=(void*)2;
 load("old");generation=2;load("new");load("newest");assert(s_pending_load && s_load_busy);unsigned before=http_calls;run_worker();assert(http_calls==before);poll();assert(worker_arg && rendered==0);run_worker();poll();assert(rendered==1 && preview_begin==1 && strcmp(last_path,"newest.gcode")==0);
 unsigned cached_calls=http_calls, cached_delays=delays, cached_clears=cleared;
 success=false;failure_code=403;load("forbidden");run_worker();poll();
 assert(http_calls==cached_calls+1 && delays==cached_delays && !s_load_busy && !s_load_timer);
 assert(s_index_ready && cleared==cached_clears && rendered==1 && !strcmp(last_path,"newest.gcode"));
 assert(!strcmp(notice,"Access denied - showing last list"));
 success=true;failure_code=0;load("newest");run_worker();poll();
 assert(!notice[0] && rendered==1 && cleared==cached_clears);
 load("detail");run_worker();detail=true;poll();assert(result && rendered==1);detail=false;poll();assert(!result && rendered==2);
 detail=embedded=true;load("inspector");run_worker();poll();assert(!result && rendered==3);detail=embedded=false;
 load("stale");run_worker();
 files_page_controller_reload(true,false,true,"offline",7125,"key");poll();
 assert(rendered==3 && s_index_ready && !strcmp(notice,"Printer offline - showing last list"));
 unsigned held_calls=http_calls,held_clears=cleared;
 files_page_controller_reload(false,false,true,"offline",7125,"key");
 assert(!strcmp(notice,"Wi-Fi offline - showing last list"));
 files_page_controller_reload(true,true,true,"",7125,"key");
 assert(!strcmp(notice,"No printer host - showing last list"));
 assert(http_calls==held_calls && !worker_arg && !s_load_timer);
 success=false;load("timeout");run_worker();poll();
 assert(http_calls==held_calls+3 && !strcmp(notice,"Request failed - showing last list"));
 success=true;load("inspector");run_worker();poll();
 assert(!notice[0] && rendered==3 && cleared==held_clears && !strcmp(last_path,"inspector.gcode"));
 task_fail=true;load("failed");assert(!s_load_busy && !s_load_timer && !worker_arg && !strcmp(notice,"Could not start - showing last list"));task_fail=false;
 load("first");load("queued");run_worker();task_fail=true;poll();task_fail=false;
 assert(!s_load_busy&&!s_load_timer&&!s_pending_load&&!worker_arg&&!strcmp(notice,"Could not start - showing last list"));
 body_fail=true;load("no_memory");run_worker();poll();assert(!strcmp(notice,"Low memory - showing last list"));body_fail=false;
 index_fail=true;load("no_index");unsigned parsed=parses;run_worker();poll();assert(parses==parsed&&!strcmp(notice,"Low memory - showing last list"));index_fail=false;
 load("notify");notification=true;files_page_controller_process_live_notification();assert(notification&&!refreshes);
 run_worker();files_page_controller_process_live_notification();assert(notification&&!refreshes);
 poll();detail=true;files_page_controller_process_live_notification();assert(notification&&!refreshes);
 detail=false;files_page_controller_process_live_notification();assert(!notification&&refreshes==1);
 files_page_controller_process_live_notification();assert(refreshes==1);
 notification=true;page=NULL;files_page_controller_process_live_notification();assert(!notification&&refreshes==1);page=(void*)2;
 load("pending");unsigned rows=rendered;files_page_controller_set_search("unlikely");files_page_controller_cycle_sort();assert(rendered==rows&&strstr(notice,"Refreshing"));run_worker();poll();assert(strstr(status,"current search"));
 empty_list=true;load("empty");run_worker();poll();assert(!s_entry_count&&s_index_ready&&strstr(status,"current search"));files_page_controller_set_search("");assert(strstr(status,"gcodes root"));files_page_controller_open_folder("subfolder");assert(strstr(status,"this folder"));empty_list=false;
 invalid_list=true;unsigned valid_previews=preview_begin;load("invalid");run_worker();poll();assert(s_index_ready&&preview_begin==valid_previews&&!strcmp(notice,"Invalid list - showing last list"));invalid_list=false;
 generation++;load("new-printer");assert(!s_folder[0]&&!s_search[0]);run_worker();poll();assert(!strcmp(last_path,"new-printer.gcode")&&cleared);
 unsigned stable_rows=rendered,stable_clears=cleared;
 files_page_controller_set_search("  ");files_page_controller_open_folder("");files_page_controller_up_folder();assert(!s_folder[0]);
 assert(rendered==stable_rows && cleared==stable_clears);
 files_page_controller_open_folder("parts/subfolder");assert(!strcmp(s_folder,"parts/subfolder"));files_page_controller_up_folder();assert(!strcmp(s_folder,"parts"));files_page_controller_up_folder();assert(!s_folder[0]);
 files_page_controller_open_folder("parts/subfolder");files_page_controller_set_search("needle");files_page_controller_up_folder();assert(!s_search[0]&&!strcmp(s_folder,"parts/subfolder"));files_page_controller_up_folder();assert(!strcmp(s_folder,"parts"));files_page_controller_open_folder("");

 files_page_controller_set_search("new-printer");stable_clears=cleared;files_page_controller_set_search("  new-printer  ");assert(cleared==stable_clears);
 files_page_controller_set_search("");assert(cleared>stable_clears);
 load("parts/subfolder/first");run_worker();poll();
 files_page_controller_open_folder("parts/subfolder");
  scroll_y=180;unsigned keep_clears=cleared,keep_previews=preview_begin,keep_restores=scroll_restores;
  unsigned before_retry=retry_previews;
 load("parts/subfolder/first");
 assert(cleared==keep_clears&&scroll_y==180&&strstr(notice,"Refreshing"));
 run_worker();poll();
  assert(cleared==keep_clears&&preview_begin==keep_previews&&scroll_y==180&&!notice[0]);
  assert(retry_previews==before_retry+1&&retry_missing==retry_previews);
 load("parts/subfolder/second");run_worker();poll();
 assert(cleared==keep_clears+1&&scroll_restores==keep_restores+1&&scroll_y==180);
 assert(!strcmp(s_folder,"parts/subfolder")&&!strcmp(last_path,"parts/subfolder/second.gcode"));
 invalid_list=true;load("bad-refresh");run_worker();poll();invalid_list=false;
 assert(!strcmp(s_folder,"parts/subfolder"));
 files_page_controller_set_search("sibling");
 load("parts/sibling");run_worker();poll();
 assert(!strcmp(s_folder,"parts")&&!strcmp(s_search,"sibling"));
 files_page_controller_up_folder();assert(!s_search[0]&&!strcmp(s_folder,"parts"));
 char oversized[161];memset(oversized,'x',160);oversized[160]=0;
 files_page_controller_open_folder(oversized);assert(!strcmp(s_folder,"parts"));
 load("parts-other/first");run_worker();poll();
 assert(!s_folder[0]&&folder_rows==1&&!strcmp(folder_paths[0],"parts-other"));
 /* Distinct case-sensitive folders, a long component and more than 24 folders. */
 s_entry_count=30;
 for(unsigned i=0;i<26;i++)snprintf(s_entries[i].path,160,"folder%02u/a.gcode",i);
 snprintf(s_entries[26].path,160,"Parts/a.gcode");
 snprintf(s_entries[27].path,160,"parts/b.gcode");
 snprintf(s_entries[28].path,160,"Parts/c.gcode");
 char long_folder[101];memset(long_folder,'x',100);long_folder[100]=0;
 snprintf(s_entries[29].path,160,"%s/a.gcode",long_folder);
 render_entries();assert(folder_rows==29);
 assert(!strcmp(folder_paths[26],"Parts")&&!strcmp(folder_paths[27],"parts"));
 assert(!strcmp(folder_paths[28],long_folder));
 files_page_controller_open_folder("parts");assert(!strcmp(last_path,"parts/b.gcode"));
 files_page_controller_open_folder(long_folder);assert(!strcmp(last_path,s_entries[29].path));
 files_page_controller_up_folder();assert(folder_rows==29);
 s_entry_count=2;
 s_entries[0]=(printer_file_entry_t){.path="z.gcode",.size=42,.modified=10};
 s_entries[1]=(printer_file_entry_t){.path="a.gcode",.size=42,.modified=10};
 s_sort_mode=FILE_SORT_NEWEST;render_entries();assert(!strcmp(last_path,"z.gcode"));
 s_sort_mode=FILE_SORT_SIZE;render_entries();assert(!strcmp(last_path,"z.gcode"));
 files_page_controller_open_folder("unlisted/folder");
 s_entry_count=FILES_PAGE_ENTRY_CAPACITY;reconcile_folder();
 assert(!strcmp(s_folder,"unlisted/folder"));
 generation++;invalid_list=true;load("first-attempt");run_worker();poll();
 assert(!s_search[0]&&!s_folder[0]);
 files_page_controller_set_search("match");
 invalid_list=false;load("match");run_worker();poll();
 assert(!strcmp(s_search,"match")&&!strcmp(last_path,"match.gcode"));
 generation++;load("other-printer");assert(!s_search[0]);run_worker();poll();
 load("reorder-a");run_worker();poll();unsigned reorder_clears=cleared;
 load("reorder-b");run_worker();poll();assert(cleared==reorder_clears&&!notice[0]);
 /* Reopening at the same LVGL address must not publish the retired request. */
 load("closing");run_worker();load("also-closing");
 assert(close_cb&&s_entries&&s_pending_load);close_cb();assert(!s_index_ready&&!s_entries&&!s_pending_load);
 unsigned published=rendered;poll();assert(rendered==published);
 load("reopened");run_worker();poll();assert(rendered==published+1&&!strcmp(last_path,"reopened.gcode"));
 close_cb();assert(allocations==frees && !s_pending_load && !s_load_busy && !s_load_timer);lv_deinit();puts("PASS: file-list HTTP/retries run outside LVGL, one worker/coalesced latest job, profile/page/serial fencing, deferred detail publication and allocation/task-failure cleanup");
}
