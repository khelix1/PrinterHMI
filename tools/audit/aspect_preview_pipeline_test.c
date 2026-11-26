#include "files_preview_identity.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_active_print.c"
#include "ui_thumbnail.h"
#include "thumbnail_render.h"
#include "printer_preview_identity.h"
#include "libs/lodepng/lodepng.h"
#define MOONRAKER_CONFIG_HOST_LENGTH 128
#include "app_preview_job.h"
bool custom_theme_color_override(uint32_t a,uint32_t b,uint32_t c,uint32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_metric_override(int32_t a,int32_t b,int32_t c,int32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_accent_override(uint8_t a,uint32_t *b){(void)a;(void)b;return false;}
bool custom_theme_surface_opacity(uint8_t *a){(void)a;return false;}
static bool fail_heap;
void *heap_caps_malloc(size_t n,uint32_t caps){(void)caps;return fail_heap?NULL:malloc(n);}
void *heap_caps_calloc(size_t n,size_t size,uint32_t caps){(void)caps;return fail_heap?NULL:calloc(n,size);}
void heap_caps_free(void *p){free(p);}
static unsigned lightboxes;
void ui_preview_lightbox_show_file_object(lv_obj_t *object,const char *file){assert(object&&file);lightboxes++;}
static lv_obj_t *card;
static lv_image_dsc_t cached;
static uint32_t cache_revision=1;
static const char *observed_file="packed.gcode";
#define dash_thumb_canvas s_active_print_thumb_canvas
#define dash_thumb_canvas_buf s_active_print_thumb_canvas_buf
#define DASH_THUMB_CANVAS_W THUMBNAIL_PREVIEW_WIDTH
#define DASH_THUMB_CANVAS_H THUMBNAIL_PREVIEW_HEIGHT
static bool dash_thumb_render_running;
static app_preview_job_t *dash_thumb_render_pending;
static lv_timer_t *dash_thumb_render_timer;
static bool locked, detail_open;
static unsigned decodes, renders, stores, failures;
static ui_thumbnail_t *printer_thumb_view;
static unsigned char *png;
static size_t png_size;
static uint32_t revision=1, config_generation=1;
static const char *host="printer";
void vTaskDelete(void *task){assert(!task);}
bool bsp_display_lock(unsigned timeout){(void)timeout;assert(!locked);locked=true;return true;}
void bsp_display_unlock(void){assert(locked);locked=false;}
uint32_t moonraker_config_generation(void){return config_generation;}
uint32_t thumbnail_manager_request_revision(void){return revision;}
bool thumbnail_manager_has_png(void){return png!=NULL;}
uint8_t *thumbnail_manager_release_png(size_t *size){*size=png_size;uint8_t *owned=png;png=NULL;return owned;}
bool ui_files_detail_is_open(void){return detail_open;}
typedef struct { const char *printer_state; const char *printer_file; uint32_t print_job_revision; } moonraker_state_t;
static bool printing=true;
static uint32_t print_job_revision, s_live_thumb_download_job;
static void moonraker_state_snapshot(moonraker_state_t *state){*state=(moonraker_state_t){printing?"printing":"standby",observed_file,print_job_revision};}
static bool printer_controller_is_live_state(const char *state){return !strcmp(state,"printing");}
static void ui_printer_preview_show(const char *state,const char *file,const char *selected){(void)state;(void)file;assert(locked&&!strcmp(selected,"packed.gcode"));}
static uint16_t *owned_cache;
static bool printer_preview_cache_take_pixels(int i,const char *h,int p,const char *f,uint16_t **pixels,int w,int ht)
{
 assert(locked&&i==0&&!strcmp(h,"printer")&&p==7125&&!strcmp(f,"packed.gcode"));
 free(owned_cache);owned_cache=*pixels;*pixels=NULL;
 cached=(lv_image_dsc_t){.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RGB565,.w=w,.h=ht,.stride=w*2},.data_size=w*ht*2,.data=(uint8_t*)owned_cache};
 cache_revision++;renders++;return true;
}
uint32_t moonraker_config_connection_revision(int i){assert(i==0);return config_generation+7;}
static bool printer_preview_store_store_png(int i,const char *h,int p,const char *f,const uint8_t *bytes,size_t n,uint32_t connection_revision)
{
 assert(!locked&&i==0&&!strcmp(h,"printer")&&p==7125&&!strcmp(f,"packed.gcode"));
 assert(thumbnail_render_is_png(bytes,n)&&connection_revision==config_generation+7);stores++;return true;
}
bool ui_dashboard_thumb_ready(void){return card && ui_active_print_thumb_box(card);}
uint32_t ui_dashboard_thumb_generation(void){return ui_active_print_thumb_generation();}
static char selected_file[160]="packed.gcode";
char *thumbnail_session_selected_file(void){return selected_file;}
lv_obj_t *ui_dashboard_thumb_box(void){return ui_active_print_thumb_box(card);}
void ui_dashboard_thumb_delete_canvas(void){ui_active_print_thumb_delete_canvas();}
void ui_dashboard_thumb_set_placeholder(const char *t){ui_active_print_thumb_set_placeholder(card,t);}
bool ui_dashboard_thumb_ensure_canvas_buffer(size_t n){return ui_active_print_thumb_ensure_canvas_buffer(n);}
void ui_dashboard_thumb_show_canvas_from_buffer(int w,int h,const char *f){ui_active_print_thumb_show_canvas_from_buffer(card,w,h,f);}

char *ui_dashboard_thumb_canvas_file(void){return ui_active_print_thumb_canvas_file();}

int moonraker_config_active_profile_index(void){return 0;}
const lv_image_dsc_t *printer_preview_cache_image(int profile,const char **file,uint32_t *revision){(void)profile;if(file)*file="packed.gcode";if(revision)*revision=cache_revision;return &cached;}
static void safe_copy(char *d,size_t n,const char *s){snprintf(d,n,"%s",s);}
bool ui_dashboard_thumb_canvas_matches(const char *file){return ui_active_print_thumb_canvas_matches(file);}
static void (*render_hook)(void);
static bool checked_render(const uint8_t *data,size_t size,uint16_t *out,int w,int h,int *pw,int *ph)
{
 assert(!locked);decodes++;
 bool ok=thumbnail_render_png_rgb565_aspect(data,size,out,w,h,pw,ph);
 if(render_hook){void(*hook)(void)=render_hook;render_hook=NULL;hook();}
 return ok;
}
typedef int BaseType_t;
#define pdPASS 1
static bool reject_timer,reject_worker,s_popup_thumb_start_pending,download_busy;
static files_preview_revision_t s_popup_thumb_revision;
static bool s_got_ip=true,s_moonraker_ok=true,sd_card_ok=true;
static unsigned render_starts,download_starts;
enum { THUMB_TARGET_LIVE, THUMB_TARGET_POPUP };
static int printer_thumb_target=THUMB_TARGET_POPUP;
static lv_timer_t *thumb_poll_timer;
static const char *preview_label;
static void printer_thumb_set_label(const char *label){preview_label=label;}
static void printer_thumb_ui_poll_cb(lv_timer_t *timer){(void)timer;}
static const char *thumbnail_session_selected_thumbnail_path(void){return "preview.png";}
static const char *moonraker_config_host(void){return host;}
static int moonraker_config_port(void){return 7125;}
static bool thumbnail_manager_force_refresh(void){return true;}
static bool thumbnail_manager_task_running(void){return download_busy;}
static void thumbnail_manager_mark_pending(void){}
static void thumbnail_manager_mark_failed(void){failures++;}
static bool thumbnail_manager_start_download_task(const char *h,int p,const char *f,const char *path,bool force,bool sd,files_preview_revision_t revision)
{
 (void)h;(void)p;(void)f;(void)sd;assert(path&&!force);assert(revision.size==s_popup_thumb_revision.size);
 assert(thumb_poll_timer);download_starts++;return !reject_worker;
}
static void (*render_worker)(void *);
static void *render_arg;
static BaseType_t xTaskCreatePinnedToCore(void (*fn)(void *),const char *name,unsigned stack,void *arg,int priority,void *handle,int core)
{
 (void)name;(void)stack;(void)priority;(void)handle;(void)core;
 assert(!render_arg);render_starts++;
 if(reject_worker)return 0;
 render_worker=fn;render_arg=arg;return pdPASS;
}
static void run_render(void){assert(render_arg);void *arg=render_arg;render_arg=NULL;render_worker(arg);assert(!locked&&!dash_thumb_render_running);}
static void load_png(unsigned char red,unsigned char blue)
{
 const unsigned char rgba[]={red,0,blue,255,red,0,blue,255};
 unsigned char *encoded=NULL;assert(!png&&!lodepng_encode32(&encoded,&png_size,rgba,2,1));
 png=malloc(png_size);assert(png);memcpy(png,encoded,png_size);lv_free(encoded);
}
static lv_timer_t *preview_test_timer(lv_timer_cb_t cb,uint32_t period,void *data)
{
 return reject_timer ? NULL : lv_timer_create(cb,period,data);
}
#define lv_timer_create preview_test_timer
#define thumbnail_render_png_rgb565_aspect checked_render
#include "aspect_dashboard_functions.h"
#undef thumbnail_render_png_rgb565_aspect
#undef lv_timer_create
static void change_profile(void){config_generation++;}
static void new_request(void){revision++;}
static void new_print(void){print_job_revision++;s_live_thumb_download_job=print_job_revision;}
static void switch_endpoint(void){host="other";}
static void replace_panel(void){lv_obj_delete(card);card=ui_active_print_create_profile(lv_screen_active(),&(ui_dashboard_rect_t){0,0,600,350},&ui_dashboard_layout_profile_for_theme(ui_theme_get_active())->active_content);}

static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){(void)a;(void)p;lv_display_flush_ready(d);}
int main(void){
 lv_init();lv_display_t *display=lv_display_create(1024,600);static uint8_t pixels[1024*40*2];lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(display,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(display,flush);
 reject_timer=true;load_png(255,0);
 assert(!dash_thumb_start_render_task(false));printer_thumb_start_delayed();
 assert(!render_starts&&!download_starts&&!dash_thumb_render_timer&&!thumb_poll_timer&&png);
 assert(!s_popup_thumb_start_pending&&!strcmp(preview_label,"PREVIEW UNAVAILABLE"));
 reject_timer=false;reject_worker=true;
 assert(dash_thumb_start_render_task(false));printer_thumb_start_delayed();
 assert(render_starts==1&&download_starts==1&&!dash_thumb_render_timer&&!thumb_poll_timer&&!png);
 assert(!dash_thumb_render_running&&!s_popup_thumb_start_pending&&strstr(preview_label,"TASK FAIL"));
 reject_worker=false;s_got_ip=false;
 printer_thumb_start_delayed();assert(download_starts==1&&thumb_poll_timer&&s_popup_thumb_start_pending);
 lv_timer_t *waiting=thumb_poll_timer;s_got_ip=true;download_busy=true;
 printer_thumb_start_delayed();assert(download_starts==1&&thumb_poll_timer==waiting&&s_popup_thumb_start_pending);
 download_busy=false;printer_thumb_start_delayed();assert(download_starts==2&&thumb_poll_timer==waiting&&!s_popup_thumb_start_pending);
 lv_timer_delete(waiting);thumb_poll_timer=NULL;
 static uint16_t source[286*215];source[0]=0x4321;
 for(unsigned theme=0;theme<5;theme++)for(unsigned large=0;large<2;large++){
  ui_theme_set_active((ui_theme_id_t)theme);ui_theme_set_accessibility((ui_accessibility_t){.large_text=large});
  card=ui_active_print_create_profile(lv_screen_active(),&(ui_dashboard_rect_t){0,0,600,350},&ui_dashboard_layout_profile_for_theme(ui_theme_get_active())->active_content);active_print_ctx_t *ctx=lv_obj_get_user_data(card);lv_obj_set_size(ctx->preview_box,420,180);
  const int sizes[][2]={{286,165},{124,215},{215,215},{286,165}};
  for(unsigned i=0;i<4;i++){
   int w=sizes[i][0],h=sizes[i][1];cached=(lv_image_dsc_t){.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RGB565,.w=w,.h=h,.stride=w*2},.data_size=w*h*2,.data=(uint8_t*)source};
   cache_revision++;
   dashboard_restore_active_profile_preview();assert(dash_thumb_canvas);
   lv_obj_t *previous=dash_thumb_canvas;lv_image_header_t header;assert(lv_image_decoder_get_info(lv_image_get_src(previous),&header)==LV_RESULT_OK);assert(header.w==w && header.h==h && header.stride==w*2);
   assert(((uint16_t*)dash_thumb_canvas_buf)[0]==0x4321);
   ui_active_print_thumb_apply_canvas_from_buffer(card,w,h,"reused.gcode");assert(dash_thumb_canvas==previous);
   assert(lv_image_decoder_get_info(lv_image_get_src(previous),&header)==LV_RESULT_OK && header.w==w && header.h==h && header.stride==w*2);
   lv_obj_update_layout(card);int scale=lv_image_get_scale(previous);assert((int64_t)w*scale<=lv_obj_get_content_width(ctx->preview_box)*256);assert((int64_t)h*scale<=lv_obj_get_content_height(ctx->preview_box)*256);
  }
  /* No redundant repaint, including pixel writes, for an unchanged bind. */
  dashboard_restore_active_profile_preview();assert(dash_thumb_canvas_buf[0]==0x4321);
  source[0]=0x9876;dashboard_restore_active_profile_preview();assert(dash_thumb_canvas_buf[0]==0x4321);
  cache_revision++;dashboard_restore_active_profile_preview();assert(dash_thumb_canvas_buf[0]==0x9876);
  source[0]=0x4321;cache_revision++;
  observed_file="subfolder/packed.gcode";dashboard_restore_active_profile_preview();
  assert(!dash_thumb_canvas);
  observed_file="No file";dashboard_restore_active_profile_preview();assert(!dash_thumb_canvas);
  observed_file="/./packed.gcode";dashboard_restore_active_profile_preview();assert(dash_thumb_canvas);
  observed_file="packed.gcode";
  unsigned failures_before=failures;
  load_png(255,0);png_size=16;assert(dash_thumb_start_render_task(false));run_render();
  assert(failures==failures_before+1);
  load_png(255,0);assert(dash_thumb_start_render_task(false));assert(!png&&dash_thumb_render_running);
  unsigned rendered_before=renders, stored_before=stores, decoded_before=decodes;
  render_hook=switch_endpoint;run_render();host="printer";
  assert(renders==rendered_before+1&&stores==stored_before+1&&decodes==decoded_before+1);
  assert(dash_thumb_canvas_buf[0]==0xf800&&cached.header.w==286&&cached.header.h==143);
  load_png(0,255);assert(dash_thumb_start_render_task(false));render_hook=change_profile;run_render();
  assert(renders==rendered_before+1&&dash_thumb_canvas_buf[0]==0xf800);config_generation=1;
  load_png(0,255);assert(dash_thumb_start_render_task(false));render_hook=new_print;run_render();
  assert(renders==rendered_before+1&&stores==stored_before+1);
  load_png(0,255);assert(dash_thumb_start_render_task(false));render_hook=new_request;run_render();
  assert(renders==rendered_before+1&&stores==stored_before+1);
  load_png(0,255);assert(dash_thumb_start_render_task(false));revision++;
  load_png(255,0);assert(dash_thumb_start_render_task(false));revision++;
  load_png(0,255);assert(dash_thumb_start_render_task(false));
  lv_timer_t *owned_timer=dash_thumb_render_timer;assert(owned_timer);
  dash_thumb_render_ui_poll_cb(NULL);dash_thumb_render_ui_poll_cb(owned_timer);
  assert(dash_thumb_render_timer==owned_timer);
  run_render();assert(renders==rendered_before+1);
  dash_thumb_render_ui_poll_cb(owned_timer);run_render();
  assert(renders==rendered_before+2&&stores==stored_before+2&&dash_thumb_canvas_buf[0]==0x001f);
  /* Recreated panel can consume the same completed request. */
  load_png(255,0);assert(dash_thumb_start_render_task(false));render_hook=replace_panel;run_render();
  assert(dash_thumb_canvas&&dash_thumb_canvas_buf[0]==0xf800);
  /* A file detail preview cannot displace the active print. */
  lv_obj_t *detail=lv_obj_create(lv_screen_active());
  printer_thumb_view=ui_thumbnail_create(detail,0,0,250,180);assert(printer_thumb_view);detail_open=true;
  load_png(0,255);assert(dash_thumb_start_render_task(true));run_render();
  assert(dash_thumb_canvas_buf[0]==0xf800);
  printing=false;load_png(0,255);assert(dash_thumb_start_render_task(true));run_render();
  assert(dash_thumb_canvas_buf[0]==0x001f);
  load_png(255,0);assert(dash_thumb_start_render_task(true));detail_open=false;run_render();
  assert(dash_thumb_canvas_buf[0]==0x001f);printing=true;printer_thumb_view=NULL;lv_obj_delete(detail);
  cached.header.stride++;dashboard_restore_active_profile_preview();assert(!dash_thumb_canvas);lv_obj_delete(card);s_active_print_thumb_canvas=NULL;heap_caps_free(s_active_print_thumb_canvas_buf);s_active_print_thumb_canvas_buf=NULL;
 }
 free(owned_cache);lv_display_delete(display);lv_deinit();puts("PASS: off-lock PNG decode and persistence, request coalescing and invalidation, current-print priority, and Dashboard canvas geometry across five themes/text sizes");
}
