#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "thumbnail_manager.c"
static size_t live_bytes;static bool fail_alloc,fail_task,fail_http;
static unsigned invalidate_during_fetch;
static uint32_t generation=1, scope;
static int profile;
int moonraker_config_active_profile_index(void){return profile;}
uint32_t moonraker_config_preview_scope(int index){assert(index==profile);return scope;}
uint32_t moonraker_config_generation(void){return generation;}
static unsigned fetches,delays,deletes;static void (*worker)(void *);static void *worker_arg;
void *heap_caps_malloc(size_t n,uint32_t flags){(void)flags;if(fail_alloc)return NULL;size_t *p=malloc(sizeof(size_t)+n);assert(p);*p=n;live_bytes+=n;return p+1;}
void *heap_caps_calloc(size_t n,size_t s,uint32_t flags){void *p=heap_caps_malloc(n*s,flags);if(p)memset(p,0,n*s);return p;}
void heap_caps_free(void *p){if(p){size_t *base=(size_t *)p-1;assert(live_bytes>=*base);live_bytes-=*base;free(base);}}
size_t strlcpy(char *out,const char *in,size_t capacity){size_t n=strlen(in);if(capacity)snprintf(out,capacity,"%s",in);return n;}
SemaphoreHandle_t xSemaphoreCreateMutex(void){return (void *)1;}
int xSemaphoreTake(SemaphoreHandle_t mutex,unsigned ticks){(void)ticks;assert(mutex);return pdTRUE;}
int xSemaphoreGive(SemaphoreHandle_t mutex){assert(mutex);return pdTRUE;}
void vSemaphoreDelete(SemaphoreHandle_t mutex){assert(mutex);}
void vTaskDelay(unsigned ticks){assert(ticks==500);delays++;}
void vTaskDelete(void *task){assert(!task);deletes++;}
int xTaskCreatePinnedToCore(void (*fn)(void *),const char *name,unsigned stack,void *arg,unsigned priority,void *handle,int core){
 assert(!strcmp(name,"thumb_dl")&&stack==8192&&priority==4&&!handle&&core==0);if(fail_task)return 0;worker=fn;worker_arg=arg;return pdPASS;
}
const char *moonraker_config_host(void){return "printer.local";}
int moonraker_config_port(void){return 7125;}
const char *moonraker_config_api_key(void){return "preview-key";}
static unsigned metadata_requests;
static bool fail_metadata, replace_during_metadata;
static char metadata_file[480];
bool moonraker_fetch_file_metadata(const char *host,int port,const char *key,const char *file,
    char *body,size_t size,int *code,esp_err_t *error)
{
 assert(!strcmp(host,"printer.local")&&port==7125&&!strcmp(key,"preview-key"));
 metadata_requests++;snprintf(metadata_file,sizeof(metadata_file),"%s",file);
 snprintf(body,size,"fixture");*code=200;*error=ESP_OK;
 if(replace_during_metadata)thumbnail_manager_mark_pending();
 return !fail_metadata;
}
bool moonraker_find_thumbnail_path(const char *body,const char *file,char *path,size_t capacity)
{
 assert(!strcmp(body,"fixture")&&file[0]);snprintf(path,capacity,".thumbs/job name.png");return true;
}
bool moonraker_fetch_thumbnail_encoded_quiet_with_api_key(const char *host,int port,const char *key,const char *path,uint8_t **bytes,size_t *length){assert(!strcmp(key,"preview-key"));
 assert(!strcmp(host,"printer.local")&&port==7125&&!strcmp(path,".thumbs/job%20name.png"));fetches++;
 if(invalidate_during_fetch==1)generation++;
 if(invalidate_during_fetch==2)thumbnail_manager_mark_pending();
 if(fail_http)return false;
 *bytes=heap_caps_malloc(8,MALLOC_CAP_SPIRAM);if(!*bytes)return false;memset(*bytes,0xab,8);*length=8;return true;
}
bool thumbnail_cache_write(const char *path,const uint8_t *bytes,size_t length){(void)path;(void)bytes;(void)length;assert(!"test unexpectedly wrote persistent storage");return false;}
static void check_cache_identity(void)
{
 char original[64], other[64], tiny[8];
 files_preview_revision_t revision={100,200};
 uint64_t key=files_preview_key("printer.local",7125,0,0,"folder/job.gcode",revision);
 assert(cache_path_for_thumbnail(key,".thumbs/job.png",original,sizeof(original)));
 assert(cache_path_for_thumbnail(key,".thumbs/job.png",other,sizeof(other))&&!strcmp(original,other));
 assert(cache_path_for_thumbnail(key,".thumbs/new.png",other,sizeof(other))&&strcmp(original,other));
 assert(!cache_path_for_thumbnail(key,"thumb.png",tiny,sizeof(tiny))&&!tiny[0]);
 assert(!cache_path_for_thumbnail(0,"thumb.png",other,sizeof(other))&&!other[0]);
 assert(thumbnail_manager_start_download_task("printer.local",7125,"folder/job.gcode",".thumbs/job name.png",false,true,revision));
 assert(((thumbnail_download_job_t *)worker_arg)->file_key==key);
 thumbnail_manager_mark_pending();worker(worker_arg);deletes=0;worker=NULL;
 profile=1;scope=8;
 assert(thumbnail_manager_start_download_task("printer.local",7125,"folder/job.gcode",".thumbs/job name.png",false,true,revision));
 assert(((thumbnail_download_job_t *)worker_arg)->file_key!=key);
 thumbnail_manager_mark_pending();worker(worker_arg);deletes=0;worker=NULL;
 profile=0;scope=UINT32_MAX;
 assert(thumbnail_manager_start_download_task("printer.local",7125,"folder/job.gcode",".thumbs/job name.png",false,true,revision));
 assert(!((thumbnail_download_job_t *)worker_arg)->file_key);
 thumbnail_manager_mark_pending();worker(worker_arg);deletes=0;worker=NULL;
 scope=0;
 revision.modified++;
 assert(thumbnail_manager_start_download_task("printer.local",7125,"folder/job.gcode",".thumbs/job name.png",false,true,revision));
 assert(((thumbnail_download_job_t *)worker_arg)->file_key!=key);
 thumbnail_manager_mark_pending();worker(worker_arg);deletes=0;worker=NULL;
 assert(thumbnail_manager_start_download_task("printer.local",7125,"folder/job.gcode",".thumbs/job name.png",true,true,(files_preview_revision_t){0}));
 worker(worker_arg);
 assert(fetches==1&&thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_READY);
 thumbnail_manager_mark_pending();fetches=0;deletes=0;worker=NULL;
}
int main(void){
 check_cache_identity();
 char long_text[193];memset(long_text,'a',sizeof(long_text)-1);long_text[192]=0;
 assert(!thumbnail_manager_start_download_task(long_text,7125,"job.gcode","thumb.png",false,false,(files_preview_revision_t){0}));
 assert(!thumbnail_manager_start_download_task("printer.local",7125,long_text,"thumb.png",false,false,(files_preview_revision_t){0}));
 assert(!thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",long_text,false,false,(files_preview_revision_t){0}));
 assert(!thumbnail_manager_start_download_task("printer.local",65536,"job.gcode","thumb.png",false,false,(files_preview_revision_t){0}));
 assert(!worker&&!live_bytes);
 assert(thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_IDLE&&!thumbnail_manager_has_png());
 uint8_t *first=heap_caps_malloc(16,MALLOC_CAP_SPIRAM);thumbnail_manager_take_png(first,16);thumbnail_manager_prepare_raw_image();
 assert(thumbnail_manager_png_data()==first&&thumbnail_manager_png_size()==16&&thumbnail_manager_image_dsc()->data==first&&thumbnail_manager_image_dsc()->data_size==16);
 uint8_t *second=heap_caps_malloc(8,MALLOC_CAP_SPIRAM);thumbnail_manager_take_png(second,8);thumbnail_manager_prepare_raw_image();assert(live_bytes==8&&thumbnail_manager_image_dsc()->data==second);
 thumbnail_manager_mark_pending();assert(thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_IDLE);
 thumbnail_manager_mark_failed();assert(thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_FAILED);
 assert(thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",".thumbs/job name.png",true,false,(files_preview_revision_t){0}));
 assert(thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_LOADING&&!thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",".thumbs/job name.png",true,false,(files_preview_revision_t){0}));
 worker(worker_arg);assert(fetches==1&&!delays&&deletes==1&&live_bytes==16&&thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_READY&&!thumbnail_manager_force_refresh());
 assert(thumbnail_manager_png_data()==second&&thumbnail_manager_image_dsc()->data==second);
 assert(thumbnail_manager_publish_download("job.gcode")&&live_bytes==8);
 assert(thumbnail_manager_image_dsc()->data==thumbnail_manager_png_data()&&thumbnail_manager_image_dsc()->data_size==8);
 fail_http=true;assert(thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",".thumbs/job name.png",true,false,(files_preview_revision_t){0}));worker(worker_arg);
 assert(fetches==4&&delays==2&&deletes==2&&live_bytes==8&&thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_FAILED&&!thumbnail_manager_task_running());
 fail_http=false;fail_task=true;assert(!thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",".thumbs/job name.png",true,false,(files_preview_revision_t){0})&&!thumbnail_manager_task_running()&&live_bytes==8);
 fail_task=false;fail_alloc=true;assert(!thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",".thumbs/job name.png",true,false,(files_preview_revision_t){0})&&live_bytes==8);fail_alloc=false;
 uint8_t *published=thumbnail_manager_png_data();
 for(unsigned mode=1;mode<=2;mode++){
  assert(thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",".thumbs/job name.png",true,false,(files_preview_revision_t){0}));
  unsigned before=fetches;
  invalidate_during_fetch=mode;worker(worker_arg);invalidate_during_fetch=0;
  assert(fetches==before+1&&thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_IDLE);
  assert(!thumbnail_manager_publish_download("job.gcode")&&thumbnail_manager_png_data()==published&&live_bytes==8);
 }
 assert(thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",".thumbs/job name.png",true,false,(files_preview_revision_t){0}));
 worker(worker_arg);
 assert(!thumbnail_manager_publish_download("other.gcode")&&thumbnail_manager_png_data()==published&&live_bytes==8);
 assert(thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",".thumbs/job name.png",true,false,(files_preview_revision_t){0}));
 unsigned before=fetches;generation++;worker(worker_arg);
 assert(fetches==before&&!thumbnail_manager_task_running()&&live_bytes==8);
 assert(thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",".thumbs/job name.png",true,false,(files_preview_revision_t){0}));
 worker(worker_arg);generation++;
 assert(!thumbnail_manager_publish_download("job.gcode")&&thumbnail_manager_png_data()==published&&live_bytes==8);
 size_t length=0;uint32_t completed_revision=thumbnail_manager_request_revision();
 uint8_t *owned=thumbnail_manager_release_png(&length);
 assert(owned==published&&length==8&&live_bytes==8);
 assert(!thumbnail_manager_image_dsc()->data&&!thumbnail_manager_image_dsc()->data_size);
 thumbnail_manager_mark_pending();
 assert(thumbnail_manager_request_revision()!=completed_revision&&live_bytes==8);
 heap_caps_free(owned);
 thumbnail_manager_clear_png();assert(!thumbnail_manager_has_png()&&!thumbnail_manager_png_data()&&!thumbnail_manager_png_size()&&!live_bytes);
 thumbnail_manager_take_png(NULL,0);assert(!live_bytes);
 assert(!thumbnail_manager_start_download_task("",7125,"job.gcode","path",false,false,(files_preview_revision_t){0}));
 /* Live requests resolve the path once, with identity checked again
  * immediately before fetching the PNG. */
 char nested[160];memset(nested,' ',150);strcpy(nested+150,".gcode");
 before=fetches;
 assert(thumbnail_manager_start_download_task("printer.local",7125,nested,NULL,true,false,(files_preview_revision_t){0}));
 assert(!metadata_requests);worker(worker_arg);
 assert(metadata_requests==1&&fetches==before+1&&strlen(metadata_file)==456);
 for(int i=0;i<150;i++)assert(!memcmp(metadata_file+i*3,"%20",3));
 assert(!strcmp(metadata_file+450,".gcode")&&thumbnail_manager_publish_download(nested));
 thumbnail_manager_clear_png();
 replace_during_metadata=true;before=fetches;
 assert(thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",NULL,true,false,(files_preview_revision_t){0}));worker(worker_arg);
 assert(metadata_requests==2&&fetches==before&&!live_bytes&&thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_IDLE);
 replace_during_metadata=false;fail_metadata=true;
 assert(thumbnail_manager_start_download_task("printer.local",7125,"job.gcode",NULL,true,false,(files_preview_revision_t){0}));worker(worker_arg);
 assert(metadata_requests==3&&fetches==before&&!live_bytes&&thumbnail_manager_result()==THUMBNAIL_MANAGER_RESULT_FAILED);
 puts("PASS: production PNG ownership/replacement/raw descriptor, result transitions, duplicate task gate, actual worker success/retries and allocation/task-failure cleanup");return 0;
}
