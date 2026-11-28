/* Real LVGL cache/descriptor lifetime with ESP allocator and lock fixtures. */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "esp_heap_caps.h"
#include "bsp/esp-bsp.h"
#include "freertos/semphr.h"
#include "custom_theme.h"
#include "moonraker_config_controller.h"
static size_t owned_bytes,allocations;static bool fail_psram;static int display_locked;static unsigned display_lock_calls;
typedef struct { size_t size; max_align_t alignment; } allocation_t;
void *heap_caps_malloc(size_t size,uint32_t caps){if(fail_psram && (caps&MALLOC_CAP_SPIRAM))return NULL;allocation_t *a=malloc(sizeof(*a)+size);assert(a);a->size=size;owned_bytes+=size;allocations++;return a+1;}
void *heap_caps_calloc(size_t n,size_t size,uint32_t caps){void *p=heap_caps_malloc(n*size,caps);if(p)memset(p,0,n*size);return p;}
void heap_caps_free(void *p){if(!p)return;allocation_t *a=(allocation_t*)p-1;assert(owned_bytes>=a->size);owned_bytes-=a->size;free(a);}
bool bsp_display_lock(unsigned timeout){assert(timeout==0||timeout==2500);assert(!display_locked);display_lock_calls++;display_locked=1;return true;}
void bsp_display_unlock(void){assert(display_locked);display_locked=0;}
int xSemaphoreTake(SemaphoreHandle_t lock,unsigned timeout){(void)lock;(void)timeout;return 1;}
int xSemaphoreGive(SemaphoreHandle_t lock){(void)lock;return 1;}
bool custom_theme_color_override(uint32_t a,uint32_t b,uint32_t c,uint32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_metric_override(int32_t a,int32_t b,int32_t c,int32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_accent_override(uint8_t a,uint32_t *b){(void)a;(void)b;return false;}
bool custom_theme_surface_opacity(uint8_t *a){(void)a;return false;}
static int active;static moonraker_profile_t profiles[MOONRAKER_CONFIG_MAX_PROFILES];
int moonraker_config_active_profile_index(void){return active;}
const moonraker_profile_t *moonraker_config_profile(int i){return i>=0 && i<MOONRAKER_CONFIG_MAX_PROFILES?&profiles[i]:NULL;}
static uint32_t profile_generation=1;
uint32_t moonraker_config_generation(void){return profile_generation;}
size_t strlcpy(char *d,const char *s,size_t n){size_t len=strlen(s);if(n){size_t c=len<n-1?len:n-1;memcpy(d,s,c);d[c]=0;}return len;}
#if defined(TEST_PROFILE)
static uint32_t connection_revisions[MOONRAKER_CONFIG_MAX_PROFILES];
uint32_t moonraker_config_connection_revision(int i){return connection_revisions[i];}
#include "printer_preview_cache.c"
static void run(void){
 static uint16_t pixels[286*215];pixels[0]=0x1234;assert(printer_preview_cache_publish_active("one.gcode",pixels,286,215));
 uint32_t revision;const lv_image_dsc_t *image=printer_preview_cache_image(0,NULL,&revision);assert(image && *(const uint16_t*)image->data==0x1234);const uint8_t *old_pixels=image->data;
 lv_image_header_t header;assert(lv_image_decoder_get_info(image,&header)==LV_RESULT_OK && header.w==286);
 size_t before=allocations;fail_psram=true;pixels[0]=0x5678;assert(printer_preview_cache_publish_active("two.gcode",pixels,286,215));assert(allocations==before && image->data==old_pixels && *(const uint16_t*)image->data==0x5678);
 assert(!printer_preview_cache_publish_active("large.gcode",pixels,900,520));assert(printer_preview_cache_matches(0,"two.gcode"));
 assert(!printer_preview_cache_publish_active("small.gcode",pixels,20,10));assert(printer_preview_cache_matches(0,"two.gcode"));fail_psram=false;
 assert(printer_preview_cache_publish_active("small.gcode",pixels,20,10));assert(lv_image_decoder_get_info(image,&header)==LV_RESULT_OK && header.w==20 && header.h==10);
 uint8_t bad_png[8]={0};assert(!printer_preview_cache_publish_png(0,"stale.local",7125,"other",bad_png,sizeof(bad_png),20,10));assert(!printer_preview_cache_publish_png(0,"printer.local",7125,"other",bad_png,sizeof(bad_png),20,10));assert(printer_preview_cache_matches(0,"small.gcode"));
 uint16_t *transferred=heap_caps_malloc(4*sizeof(*transferred),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 uint16_t *original=transferred;transferred[0]=0x07e0;before=allocations;
 assert(!printer_preview_cache_take_pixels(0,"stale.local",7125,"offscreen.gcode",&transferred,2,2));
 assert(transferred==original&&printer_preview_cache_matches(0,"small.gcode"));
 assert(printer_preview_cache_take_pixels(0,"printer.local",7125,"offscreen.gcode",&transferred,2,2));
 assert(!transferred&&allocations==before&&image->data==(const uint8_t*)original&&original[0]==0x07e0);
 profile_generation++;assert(printer_preview_cache_matches(0,"offscreen.gcode"));
 connection_revisions[0]++;
 assert(!printer_preview_cache_matches(0,"offscreen.gcode")&&!printer_preview_cache_image(0,NULL,NULL)&&image->data);
 printer_preview_cache_invalidate(0);assert(!printer_preview_cache_image(0,NULL,NULL));assert(image->data);assert(printer_preview_cache_publish_active("three.gcode",pixels,20,10));uint32_t next;printer_preview_cache_image(0,NULL,&next);assert(next>revision);
 for(active=1;active<MOONRAKER_CONFIG_MAX_PROFILES;active++)assert(printer_preview_cache_publish_active("profile.gcode",pixels,286,215));
 assert(owned_bytes<=sizeof(preview_slot_t)*MOONRAKER_CONFIG_MAX_PROFILES+(size_t)286*215*2*MOONRAKER_CONFIG_MAX_PROFILES);
 active=0;printer_preview_cache_image(0,NULL,&revision);printer_preview_cache_reset();assert(owned_bytes==sizeof(preview_slot_t)*MOONRAKER_CONFIG_MAX_PROFILES);assert(printer_preview_cache_publish_active("reset.gcode",pixels,20,10));printer_preview_cache_image(0,NULL,&next);assert(next>revision);printer_preview_cache_reset();
 puts("PASS: profile buffer reuse, dimension/header invalidation, PSRAM/budget failures, stale/bad PNG rejection and revisions");
}
#elif defined(TEST_ROWS)
static uint32_t scope;
uint32_t moonraker_config_preview_scope(int index){assert(index==active);return scope;}
#include "files_row_preview.c"
#include "libs/lodepng/lodepng.h"

static bool metadata_fail,download_fail,bump_profile_in_fetch,fail_send;
static unsigned metadata_requests,thumbnail_requests;
static unsigned char *test_png;
static size_t test_png_size;
static char downloaded[768];
static const char *metadata_reply;
static const char *expected_metadata_file="file.gcode";
static const char *expected_api_key="key";
void thumbnail_manager_url_encode(const char *in,char *out,size_t size){assert(strlen(in)<size);snprintf(out,size,"%s",in);}
bool moonraker_fetch_file_metadata(const char *host,int port,const char *key,const char *file,char *out,size_t size,int *code,esp_err_t *error){
  assert(!strcmp(host,"printer.local")&&port==7125&&!strcmp(key,expected_api_key)&&!strcmp(file,expected_metadata_file));metadata_requests++;
 *code=metadata_fail?500:200;*error=metadata_fail?ESP_FAIL:ESP_OK;
 snprintf(out,size,"%s",metadata_reply);if(bump_profile_in_fetch){bump_profile_in_fetch=false;profile_generation++;}return !metadata_fail;
}
bool moonraker_fetch_thumbnail_encoded_with_api_key(const char *host,int port,const char *key,const char *path,uint8_t **out,size_t *size){
  assert(!strcmp(host,"printer.local")&&port==7125&&!strcmp(key,expected_api_key));thumbnail_requests++;snprintf(downloaded,sizeof(downloaded),"%s",path);
 if(download_fail)return false;
 *size=test_png?test_png_size:4;*out=heap_caps_malloc(*size,MALLOC_CAP_SPIRAM);
 if(test_png)memcpy(*out,test_png,*size);else memset(*out,0,*size);return true;
}
static void source_checks(void){
 char path[192],tiny[4];
 metadata_reply="{\"result\":{\"thumbnails\":[{\"width\":900,\"height\":520,\"relative_path\":\"large.png\"},{\"width\":32,\"height\":32,\"relative_path\":\"tiny.png\"},{\"width\":96,\"height\":56,\"relative_path\":\"row.png\"},{\"width\":300,\"height\":175,\"relative_path\":\"medium.png\"}]}}";
 assert(moonraker_metadata_thumbnail_path(metadata_reply,"part.gcode",ROW_PREVIEW_WIDTH,path,sizeof(path))&&!strcmp(path,"row.png"));
 assert(!moonraker_metadata_thumbnail_path(metadata_reply,"part.gcode",ROW_PREVIEW_WIDTH,tiny,sizeof(tiny))&&!tiny[0]);
 assert(moonraker_metadata_thumbnail_path("{\"result\":{\"thumbnails\":[{\"width\":32,\"height\":32,\"relative_path\":\"32.png\"},{\"width\":64,\"height\":64,\"relative_path\":\"64.png\"}]}}","part.gcode",ROW_PREVIEW_WIDTH,path,sizeof(path))&&!strcmp(path,"64.png"));
 assert(moonraker_metadata_thumbnail_path("{\"result\":{\"thumbnails\":[{\"relative_path\":\"unknown.png\"}]}}","part.gcode",ROW_PREVIEW_WIDTH,path,sizeof(path))&&!strcmp(path,"unknown.png"));
 assert(moonraker_metadata_thumbnail_path("{\"result\":{\"thumbnails\":[{\"width\":900,\"height\":520,\"relative_path\":\"only-large.png\"}]}}","part.gcode",ROW_PREVIEW_WIDTH,path,sizeof(path))&&!strcmp(path,"only-large.png"));
 assert(moonraker_metadata_thumbnail_path("{\"result\":{\"thumbnails\":[{\"width\":1e309,\"height\":999,\"relative_path\":\"invalid-size.png\"},{\"width\":0,\"height\":96,\"relative_path\":\"zero.png\"},{\"width\":56,\"height\":96,\"relative_path\":\"portrait.png\"}]}}","part.gcode",ROW_PREVIEW_WIDTH,path,sizeof(path))&&!strcmp(path,"portrait.png"));
 const char *bad[]={"bad json","{}","{\"result\":{\"thumbnails\":[]}}","{\"result\":{\"thumbnails\":[{\"relative_path\":\"\"},{\"relative_path\":42}]}}"};
 for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++){assert(!moonraker_metadata_thumbnail_path(bad[i],"part.gcode",ROW_PREVIEW_WIDTH,path,sizeof(path))&&!path[0]);}
 row_preview_slot_t slot={.generation=s_generation,.state=ROW_PREVIEW_LOADING};
 row_preview_job_t job={.slot=0,.generation=s_generation};
 s_slots=&slot;s_lock=(void*)1;s_profile_generation=profile_generation;
 strcpy(slot.file,"file.gcode");
 uint8_t *png=NULL;size_t size=0;
 assert(fetch_preview_png(&job,"printer.local",7125,"key","file.gcode",&png,&size));heap_caps_free(png);assert(metadata_requests==1&&thumbnail_requests==1&&!strcmp(downloaded,"row.png"));
 metadata_fail=true;assert(!fetch_preview_png(&job,"printer.local",7125,"key","file.gcode",&png,&size)&&!png&&!size);metadata_fail=false;
 download_fail=true;assert(!fetch_preview_png(&job,"printer.local",7125,"key","file.gcode",&png,&size)&&!png&&!size);download_fail=false;
 metadata_reply="{\"result\":{\"thumbnails\":["
    "{\"width\":96,\"height\":56,\"relative_path\":\"../row.png\"},"
    "{\"width\":300,\"height\":175,\"relative_path\":\"medium.png\"}]}}";
 expected_metadata_file="folder/sub/file.gcode";strcpy(slot.file,expected_metadata_file);
 assert(fetch_preview_png(&job,"printer.local",7125,"key",expected_metadata_file,&png,&size));heap_caps_free(png);
 assert(!strcmp(downloaded,"folder/sub/medium.png"));expected_metadata_file="file.gcode";
 s_slots=NULL;s_lock=NULL;
 assert(!owned_bytes);assert(ROW_PREVIEW_SLOT_COUNT>=64&&ROW_PREVIEW_QUEUE_LENGTH>=64&&ROW_PREVIEW_WIDTH==96&&ROW_PREVIEW_HEIGHT==96);
 puts("PASS: smallest adequate source, portrait/missing/invalid dimensions, large-only fallback, malformed metadata and fresh fetch failure cleanup");
}
static row_preview_job_t queued[ROW_PREVIEW_QUEUE_LENGTH];static unsigned queued_count;static bool run_worker;static jmp_buf worker_end;
QueueHandle_t xQueueCreate(unsigned count,size_t size){assert(count==64&&size==sizeof(row_preview_job_t));return queued;}
int xQueueReset(QueueHandle_t q){assert(q==queued);queued_count=0;return pdTRUE;}
int xQueueSend(QueueHandle_t q,const void *job,unsigned timeout){assert(q==queued&&timeout==0);if(fail_send||queued_count==64)return 0;queued[queued_count++]=*(const row_preview_job_t *)job;return pdTRUE;}
int xQueueReceive(QueueHandle_t q,void *job,unsigned timeout){assert(q==queued&&timeout==portMAX_DELAY);if(!queued_count){assert(run_worker);longjmp(worker_end,1);}*(row_preview_job_t *)job=queued[0];memmove(queued,queued+1,--queued_count*sizeof(*queued));return pdTRUE;}
SemaphoreHandle_t xSemaphoreCreateMutex(void){return (void *)1;}
int xTaskCreatePinnedToCore(void (*fn)(void*),const char *name,unsigned stack,void *arg,unsigned priority,void *task,int core){(void)name;(void)stack;(void)arg;(void)priority;(void)task;(void)core;assert(fn==preview_worker);return pdPASS;}
static void drain_worker(void){run_worker=true;if(!setjmp(worker_end))preview_worker(NULL);run_worker=false;}
static int delivered;static lv_obj_t *consumer;
static void ready(const char *file,const lv_image_dsc_t *image){
 assert(display_locked && (expected_metadata_file ? !strcmp(file,expected_metadata_file) : !strncmp(file,"job",3)));
 delivered++;lv_image_set_src(consumer,image);
}
static void draw_previews(void)
{
 assert(!display_locked && s_publish_timer);
 display_locked=1;
 publish_previews(s_publish_timer);
 display_locked=0;
}
static void run(void){
  source_checks();
  s_slots=heap_caps_calloc(ROW_PREVIEW_SLOT_COUNT,sizeof(*s_slots),MALLOC_CAP_SPIRAM);s_lock=(void*)1;s_generation=1;s_profile_generation=profile_generation;s_slots[0].generation=1;strcpy(s_slots[0].file,"file.gcode");s_slots[0].state=ROW_PREVIEW_LOADING;s_ready_cb=ready;consumer=lv_image_create(lv_screen_active());
  s_publish_timer=lv_timer_create(publish_previews,50,NULL);assert(s_publish_timer);
  row_preview_job_t job={.slot=0,.generation=1};
  uint16_t *pixels=heap_caps_malloc(96*96*2,MALLOC_CAP_SPIRAM);pixels[0]=0x1234;uint16_t *expected=pixels;
  stage_preview_result(&job,"file.gcode",&pixels,true,96,55);
  assert(!pixels&&s_slots[0].pixels==expected&&!delivered&&!s_slots[0].image.data);
  draw_previews();
  lv_image_header_t header;
  assert(delivered==1&&lv_image_decoder_get_info(&s_slots[0].image,&header)==LV_RESULT_OK);
  assert(header.w==96&&header.h==55&&header.stride==192&&s_slots[0].image.data_size==96*55*2);
 /* Unchanged decoded images must survive a new list generation with no queue,
  * HTTP or new pixel allocation. Changed revisions must not reuse them. */
 printer_file_entry_t entry={.path="file.gcode",.size=100,.modified=200};
 s_queue=queued;s_worker_started=true;strlcpy(s_host,"printer.local",sizeof(s_host));strlcpy(s_api_key,"key",sizeof(s_api_key));s_port=7125;
 s_slots[0].state=ROW_PREVIEW_READY;s_slots[0].revision=files_preview_key(s_host,s_port,0,0,entry.path,(files_preview_revision_t){entry.size,entry.modified});
 expected=s_slots[0].pixels;size_t allocated_before=allocations;unsigned reads_before=metadata_requests;int delivered_before=delivered;
 bsp_display_lock(0);files_row_preview_begin("printer.local",7125,"key",true,&entry,1,ready);files_row_preview_request(entry.path);bsp_display_unlock();
 assert(!queued_count&&delivered==delivered_before+1&&allocations==allocated_before&&s_slots[0].pixels==expected&&metadata_requests==reads_before);
 /* Changed file revision misses RAM, then a valid RGB SD entry bypasses PNG,
  * metadata and thumbnail HTTP in the actual worker. */
 entry.modified++;uint64_t next_revision=files_preview_key(s_host,s_port,0,0,entry.path,(files_preview_revision_t){entry.size,entry.modified});
 uint16_t rgb[96*55];for(unsigned i=0;i<96*55;i++)rgb[i]=0x4567;
 assert(files_row_rgb_store(next_revision,rgb,96,55));
  bsp_display_lock(0);lv_image_set_src(consumer,NULL);files_row_preview_begin("printer.local",7125,"key",true,&entry,1,ready);
  assert(s_slots[0].state==ROW_PREVIEW_IDLE&&!s_slots[0].pixels);
  files_row_preview_request(entry.path);bsp_display_unlock();assert(queued_count==1);
  delivered_before=delivered;drain_worker();
  assert(delivered==delivered_before&&s_slots[0].state==ROW_PREVIEW_RENDERED);
  draw_previews();
  assert(delivered==delivered_before+1&&metadata_requests==reads_before&&*(const uint16_t *)s_slots[0].image.data==0x4567);
 /* A real PNG miss decodes off-lock, keeps its aspect ratio and pixel
   * channels, and stages without taking the display mutex. */
 const unsigned char rgba[]={255,0,0,255,0,0,255,255};
 assert(!lodepng_encode32(&test_png,&test_png_size,rgba,2,1));
 entry.modified++;
  bsp_display_lock(0);lv_image_set_src(consumer,NULL);files_row_preview_begin("printer.local",7125,"key",false,&entry,1,ready);files_row_preview_request(entry.path);bsp_display_unlock();
  unsigned locks=display_lock_calls;delivered_before=delivered;drain_worker();
  assert(delivered==delivered_before&&display_lock_calls==locks);
  draw_previews();assert(delivered==delivered_before+1);
 assert(s_slots[0].image.header.w==96&&s_slots[0].image.header.h==48);
 assert(s_slots[0].pixels[0]==0xf800&&s_slots[0].pixels[95]==0x001f);
 /* The same browser session can close with work pending. A late result
  * must never publish, and reopening should reuse completed rows. */
 printer_file_entry_t set[]={entry,{.path="queued.gcode",.modified=42,.size=100}};
 bsp_display_lock(0);files_row_preview_begin("printer.local",7125,"key",false,set,2,ready);
  files_row_preview_request(set[1].path);assert(queued_count==1);
  row_preview_job_t late=queued[0];s_slots[late.slot].state=ROW_PREVIEW_LOADING;
  uint16_t *staged=heap_caps_malloc(2,MALLOC_CAP_SPIRAM);
  stage_preview_result(&late,set[1].path,&staged,true,1,1);
  assert(!staged&&s_slots[late.slot].state==ROW_PREVIEW_RENDERED);
  size_t before_close=owned_bytes;
  files_row_preview_suspend();files_row_preview_request(set[1].path);
  bsp_display_unlock();assert(!queued_count&&!s_ready_cb&&!s_publish_timer&&owned_bytes==before_close-2);
 locks=display_lock_calls;delivered_before=delivered;
 uint16_t *late_pixels=heap_caps_malloc(2,MALLOC_CAP_SPIRAM);
  stage_preview_result(&late,set[1].path,&late_pixels,true,1,1);
 assert(late_pixels&&delivered==delivered_before&&display_lock_calls==locks);
 heap_caps_free(late_pixels);
 bsp_display_lock(0);files_row_preview_begin("printer.local",7125,"key",false,set,2,ready);
 files_row_preview_request(entry.path);bsp_display_unlock();
 assert(!queued_count&&delivered==delivered_before+1);
 /* Truncated PNG with a recognizable signature must not fall back to
  * display-thread decoding and must not publish. */
 test_png_size=16;entry.modified++;
  bsp_display_lock(0);lv_image_set_src(consumer,NULL);files_row_preview_begin("printer.local",7125,"key",false,&entry,1,ready);files_row_preview_request(entry.path);bsp_display_unlock();
 locks=display_lock_calls;delivered_before=delivered;drain_worker();
  assert(delivered==delivered_before&&display_lock_calls==locks&&s_slots[0].state==ROW_PREVIEW_FAILED);
  files_row_preview_request(entry.path);assert(!queued_count);
  files_row_preview_retry_failed();files_row_preview_request(entry.path);assert(queued_count==1);
  drain_worker();draw_previews();assert(delivered==delivered_before&&s_slots[0].state==ROW_PREVIEW_FAILED);
 lv_free(test_png);test_png=NULL;
 unsigned char wide_rgba[2049*4]={0};
 assert(!lodepng_encode32(&test_png,&test_png_size,wide_rgba,2049,1));
 int out_w=1,out_h=1;uint16_t unchanged=0xabcd;
 assert(!thumbnail_render_png_rgb565_aspect(test_png,test_png_size,&unchanged,1,1,&out_w,&out_h));
 assert(!out_w&&!out_h&&unchanged==0xabcd);
 lv_free(test_png);test_png=NULL;
 /* Credential/profile changes must invalidate the in-memory fast path. */
 bsp_display_lock(0);files_row_preview_begin("printer.local",7125,"different-key",true,&entry,1,ready);assert(s_slots[0].state==ROW_PREVIEW_IDLE);bsp_display_unlock();
 s_slots[0].state=ROW_PREVIEW_READY;profile_generation++;delivered_before=delivered;
 bsp_display_lock(0);files_row_preview_request(entry.path);bsp_display_unlock();assert(!queued_count&&delivered==delivered_before);
 bsp_display_lock(0);files_row_preview_begin("printer.local",7125,"different-key",true,&entry,1,ready);assert(s_slots[0].state==ROW_PREVIEW_IDLE);bsp_display_unlock();
 /* A different slot or a connection edit at the same endpoint misses the
  * old SD key, even after a refresh with the same file metadata. */
 uint64_t prior=s_slots[0].revision;
 active=1;profile_generation++;
 bsp_display_lock(0);files_row_preview_begin("printer.local",7125,"different-key",true,&entry,1,ready);bsp_display_unlock();
 assert(prior&&s_slots[0].revision&&s_slots[0].revision!=prior);
 prior=s_slots[0].revision;scope=1;profile_generation++;
 bsp_display_lock(0);files_row_preview_begin("printer.local",7125,"different-key",true,&entry,1,ready);bsp_display_unlock();
 assert(s_slots[0].revision&&s_slots[0].revision!=prior);
 scope=UINT32_MAX;profile_generation++;
 bsp_display_lock(0);files_row_preview_begin("printer.local",7125,"key",true,&entry,1,ready);files_row_preview_request(entry.path);bsp_display_unlock();
 assert(!s_slots[0].revision&&queued_count==1);
 assert(!lodepng_encode32(&test_png,&test_png_size,rgba,2,1));
  delivered_before=delivered;drain_worker();draw_previews();
 assert(delivered==delivered_before+1&&s_slots[0].state==ROW_PREVIEW_READY);
  lv_free(test_png);test_png=NULL;
 active=0;scope=0;profile_generation++;
 /* A profile change during metadata must prevent the PNG request. */
  char long_key[MOONRAKER_CONFIG_API_KEY_LENGTH];memset(long_key,'k',sizeof(long_key)-1);long_key[sizeof(long_key)-1]='\0';
  expected_api_key=long_key;
  entry.modified+=100;bsp_display_lock(0);lv_image_set_src(consumer,NULL);files_row_preview_begin("printer.local",7125,long_key,true,&entry,1,ready);files_row_preview_request(entry.path);bsp_display_unlock();
 size_t stable_allocated=owned_bytes;delivered_before=delivered;bump_profile_in_fetch=true;unsigned images_before=thumbnail_requests;drain_worker();
  assert(delivered==delivered_before&&owned_bytes==stable_allocated&&thumbnail_requests==images_before);
  draw_previews();assert(!s_publish_timer);
 /* Queueing the entire catalogue cannot strand later rows. */
 printer_file_entry_t *catalog=calloc(64,sizeof(*catalog));assert(catalog);
 for(unsigned i=0;i<64;i++){snprintf(catalog[i].path,sizeof(catalog[i].path),"job%u.gcode",i);catalog[i].size=100+i;catalog[i].modified=500+i;}
 bsp_display_lock(0);files_row_preview_begin("printer.local",7125,"key",false,catalog,64,ready);
 fail_send=true;uint64_t revision=s_slots[0].revision;
 files_row_preview_request(catalog[0].path);
 assert(!queued_count&&s_slots[0].state==ROW_PREVIEW_IDLE&&s_slots[0].revision==revision);
  fail_send=false;
  for(unsigned i=0;i<64;i++)files_row_preview_request(catalog[i].path);
  bsp_display_unlock();assert(queued_count==64);
  /* A busy display can accumulate completed renders, but a tick binds only a
   * bounded batch. The rest remain available for the next tick. */
  for(unsigned i=0;i<6;i++){
   row_preview_job_t rendered=queued[i];
   s_slots[rendered.slot].state=ROW_PREVIEW_LOADING;
   uint16_t *pixel=heap_caps_calloc(1,2,MALLOC_CAP_SPIRAM);
   stage_preview_result(&rendered,catalog[i].path,&pixel,true,1,1);
   assert(!pixel);
  }
  expected_metadata_file=NULL;delivered_before=delivered;
  draw_previews();assert(delivered==delivered_before+ROW_PREVIEW_PUBLISH_BATCH);
  draw_previews();assert(delivered==delivered_before+6);
  free(catalog);
  puts("PASS: decoded RAM reuse without allocations/HTTP/queue, file revision invalidation, actual RGB-hit worker, credential/profile fences and all 64 requests queued");
  lv_obj_delete(consumer);files_row_preview_suspend();
  for(int i=0;i<ROW_PREVIEW_SLOT_COUNT;i++)reset_slot_image(&s_slots[i]);
  heap_caps_free(s_slots);s_slots=NULL;assert(!owned_bytes);
  puts("PASS: off-lock PNG decode, invalid/oversized PNG, failed preview retry, batched UI delivery and close/reopen");
}
#else
#include "ui_preview_lightbox.c"
int xQueueReceive(QueueHandle_t queue,void *job,unsigned timeout)
{
 (void)queue;(void)job;(void)timeout;
 assert(!"fallback-only Lightbox should have no queued work");
 return 0;
}
static void run(void){
 uint16_t *source=malloc(286*215*2);for(int i=0;i<286*215;i++)source[i]=0x1234;
 lv_image_dsc_t image={.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RGB565,.w=286,.h=215,.stride=572},.data_size=286*215*2,.data=(uint8_t*)source};
 for(int i=0;i<12;i++){
  preview_lightbox_show_image(&image);assert(s_preview_lightbox && s_preview_image && s_fallback_pixels);
  const lv_image_dsc_t *snapshot=lv_image_get_src(s_preview_image);assert(snapshot!=&image && snapshot->data!=(uint8_t*)source);assert(((const uint16_t*)snapshot->data)[0]==0x1234);
  source[0]=0xabcd;assert(((const uint16_t*)snapshot->data)[0]==0x1234);source[0]=0x1234;
  assert(owned_bytes==286*215*2);ui_preview_lightbox_close();assert(!s_fallback_pixels && !s_fullscreen_pixels && !owned_bytes);
 }
 fail_psram=true;preview_lightbox_show_image(&image);assert(s_preview_lightbox && !s_fallback_pixels);assert(!lv_image_get_src(s_preview_image));ui_preview_lightbox_close();fail_psram=false;free(source);
 uint16_t *large=calloc(900*520,2);image.header.w=900;image.header.h=520;image.header.stride=1800;image.data_size=900*520*2;image.data=(uint8_t*)large;preview_lightbox_show_image(&image);assert(owned_bytes<=286*215*2);free(large);assert(s_fallback_image.data);ui_preview_lightbox_close();assert(!owned_bytes);
 puts("PASS: fullscreen owned fallback, immutable snapshot, bounded large-source fit, allocation failure and repeated close cleanup");
}
#endif
int main(void){lv_init();lv_display_create(1024,600);for(int i=0;i<MOONRAKER_CONFIG_MAX_PROFILES;i++){profiles[i].configured=true;strcpy(profiles[i].host,"printer.local");profiles[i].port=7125;}run();lv_deinit();}
