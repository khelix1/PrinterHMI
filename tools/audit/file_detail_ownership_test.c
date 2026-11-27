#include "file_detail_loader.c"
#include "encoder.inc"
#include <assert.h>
static void (*pending)(void *);
static void *argument;
static uint32_t profile=1;
static unsigned callbacks,fetches;
static bool fail_task,change_profile,fail_timer;
static bool denied;
static bool unreadable_metadata;
static unsigned transient_failures;
static char expected_key[MOONRAKER_CONFIG_API_KEY_LENGTH];
size_t strlcpy(char *out,const char *in,size_t size){size_t n=strlen(in);if(size){size_t take=n<size-1?n:size-1;memcpy(out,in,take);out[take]=0;}return n;}
uint32_t moonraker_config_generation(void){return profile;}
int xTaskCreatePinnedToCore(void(*fn)(void*),const char*n,unsigned stack,void*arg,unsigned priority,void*handle,int core){(void)n;(void)stack;(void)priority;(void)handle;(void)core;if(fail_task)return 0;assert(!pending);pending=fn;argument=arg;return 1;}
lv_timer_t *lv_timer_create(lv_timer_cb_t cb,uint32_t period,void *data)
{
 assert(cb==detail_poll&&period==50&&!data);
 return fail_timer ? NULL : (lv_timer_t *)&pending;
}
void lv_timer_delete(lv_timer_t *timer){assert(timer==(lv_timer_t *)&pending);}
static void draw(void){assert(s_poll_timer);detail_poll(s_poll_timer);}
bool moonraker_fetch_file_metadata(const char*h,int p,const char*k,const char*f,char*b,size_t size,int*c,esp_err_t*e){
 assert(!strcmp(h,"printer.local")&&p==7125);assert(!strcmp(k,expected_key));
 if (strlen(f)==456) {for(int i=0;i<150;i++)assert(!memcmp(f+3*i,"%20",3));assert(!strcmp(f+450,".gcode"));}
 else assert(!strcmp(f,"latest.gcode"));
 fetches++;
 if(change_profile)profile++;
 if(transient_failures){transient_failures--;*c=503;*e=ESP_FAIL;return false;}
 snprintf(b,size,"{}");*c=denied?403:200;*e=ESP_OK;return !denied;
}
bool printer_files_build_metadata_text(const char*f,const char*b,char*t,size_t ts,char*m,size_t ms,files_preview_revision_t *revision){
 (void)f;(void)b;
 *revision=(files_preview_revision_t){0};
 if(unreadable_metadata)return false;
 *revision=(files_preview_revision_t){4400,567.25};snprintf(t,ts,"thumb.png");snprintf(m,ms,"ok");return true;
}
static void ready(const char*f,bool ok,const char*m,const char*t,files_preview_revision_t revision){assert(revision.size==4400&&revision.modified==567.25);(void)f;assert(ok&&!strcmp(m,"ok")&&!strcmp(t,"thumb.png"));callbacks++;}
static void rejected(const char*f,bool ok,const char*m,const char*t,files_preview_revision_t revision){
 assert(f&&!ok&&!*t&&!revision.size);
 assert(strstr(m,denied?"HTTP 403":"Unable to start"));
 callbacks++;
}
static void unreadable(const char*f,bool ok,const char*m,const char*t,files_preview_revision_t revision){
 assert(f&&!ok&&!*t&&!revision.size);
 assert(!strcmp(m,"Unable to read the file metadata response."));
 callbacks++;
}
static void work(void){void(*fn)(void*)=pending;pending=NULL;fn(argument);}
int main(void){char file[160];memset(file,' ',150);strcpy(file+150,".gcode");memset(expected_key,'k',159);expected_key[159]=0;
 char exact[7], too_short[6], untouched='z';
 thumbnail_manager_url_encode(" #",exact,sizeof(exact));assert(!strcmp(exact,"%20%23"));
 thumbnail_manager_url_encode(" #",too_short,sizeof(too_short));assert(!too_short[0]);
 thumbnail_manager_url_encode("a",&untouched,0);assert(untouched=='z');
 thumbnail_manager_url_encode("a",NULL,1);
 assert(file_detail_loader_start("printer.local",7125,expected_key,file,ready));work();assert(!callbacks&&fetches==1&&s_completed);draw();assert(callbacks==1&&!s_poll_timer);
 assert(file_detail_loader_start("printer.local",7125,expected_key,file,ready));file_detail_loader_cancel();work();assert(callbacks==1&&fetches==1);
 assert(file_detail_loader_start("printer.local",7125,expected_key,file,ready));change_profile=true;work();change_profile=false;draw();assert(callbacks==1&&!s_poll_timer);
 assert(file_detail_loader_start("printer.local",7125,expected_key,file,ready));work();assert(s_completed);
 file_detail_loader_cancel();assert(callbacks==1&&!s_completed&&!s_poll_timer);
 assert(file_detail_loader_start("printer.local",7125,expected_key,file,ready));
 void *old_arg=argument;unsigned before=fetches;
 assert(file_detail_loader_start("printer.local",7125,expected_key,"skipped.gcode",ready));
 assert(file_detail_loader_start("printer.local",7125,expected_key,"latest.gcode",ready));
 draw();assert(argument==old_arg&&pending&&s_waiting&&fetches==before);
 work();assert(fetches==before&&!pending&&!s_completed);
 draw();assert(pending&&!s_waiting);
 work();assert(s_completed&&!strcmp(s_completed->file,"latest.gcode"));
 draw();assert(callbacks==2&&fetches==before+1&&!s_completed&&!s_poll_timer);
 assert(file_detail_loader_start("printer.local",7125,expected_key,file,ready));
 assert(file_detail_loader_start("printer.local",7125,expected_key,"latest.gcode",rejected));
 work();fail_task=true;draw();fail_task=false;
 assert(callbacks==3&&!pending&&!s_poll_timer&&!s_waiting&&!worker_busy());
 denied=true;before=fetches;
 assert(file_detail_loader_start("printer.local",7125,expected_key,file,rejected));
 work();draw();denied=false;
  assert(callbacks==4&&fetches==before+1&&!s_poll_timer);
  before=fetches;transient_failures=1;unreadable_metadata=true;
  assert(file_detail_loader_start("printer.local",7125,expected_key,file,unreadable));
  work();draw();unreadable_metadata=false;
  assert(callbacks==5&&fetches==before+3&&!s_poll_timer);
 char oversized[161];memset(oversized,'x',160);oversized[160]=0;
 assert(!file_detail_loader_start("printer.local",65536,expected_key,file,ready));assert(!file_detail_loader_start("printer.local",7125,oversized,file,ready));assert(!file_detail_loader_start("printer.local",7125,expected_key,oversized,ready));assert(!pending);
 fail_timer=true;assert(!file_detail_loader_start("printer.local",7125,expected_key,file,ready)&&!pending);
 fail_timer=false;fail_task=true;assert(!file_detail_loader_start("printer.local",7125,expected_key,file,ready));
  puts("PASS: full-length API key and URL encoding; stale results discarded; latest selection wins; permission rejection is final; retries report the latest failure; job/timer failures recover");return 0;
}
