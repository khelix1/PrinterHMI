#include "lvgl.h"
#include "keyboard_layout_checks.h"
/* Real Console layout/dialogs and themed button press/focus styling. Transport is a fixture. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "custom_theme.h"
#include "ui_widgets.h"
#include "ui_studio_layout.h"
#include "ui_theme_preview.h"
static bool reject_console_timer;
static lv_timer_t *console_test_timer(lv_timer_cb_t cb, uint32_t period, void *data)
{
    return reject_console_timer ? NULL : lv_timer_create(cb, period, data);
}
#define lv_timer_create console_test_timer
#include "ui_console.c"
#undef lv_timer_create
static moonraker_state_t state;
static uint32_t generation=1,sequence=64;
static size_t entries=64;
static bool temperature_rows;
static unsigned sends,invalidations;
static bool accept=true,long_messages;
static void (*send_hook)(void),(*log_hook)(void),(*error_hook)(void),(*history_hook)(void);
static char sent[CONSOLE_COMMAND_MAX+1];
bool custom_theme_color_override(uint32_t a,uint32_t b,uint32_t c,uint32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_metric_override(int32_t a,int32_t b,int32_t c,int32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_accent_override(uint8_t a,uint32_t *b){(void)a;(void)b;return false;}
bool custom_theme_surface_opacity(uint8_t *a){(void)a;return false;}
uint32_t moonraker_config_generation(void){return generation;}
const char *moonraker_config_active_profile_name(void){return "Workshop printer";}
void moonraker_state_snapshot(moonraker_state_t *o){*o=state;}
void ui_toast_show(ui_status_kind_t k,const char *t,const char *d){(void)k;(void)t;(void)d;}
size_t console_controller_count(void){return entries;}
uint32_t console_controller_latest_sequence(void){return sequence;}
bool console_controller_get(size_t i,console_entry_t *e){if(i>=entries)return false;memset(e,0,sizeof(*e));e->sequence=console_sequence_at(sequence,i);if(temperature_rows){
 const char *reports[]={"OK T0:210.0 /210.0","chamber_sensor:28.0 /0.0","T0:210.0 /210.0"};
 e->type=i==2?CONSOLE_ENTRY_WARNING:CONSOLE_ENTRY_RESPONSE;
 snprintf(e->message,sizeof(e->message),"%s",reports[i%3]);return true;
 }e->type=i%2?CONSOLE_ENTRY_ERROR:CONSOLE_ENTRY_RESPONSE;snprintf(e->message,sizeof(e->message),"Message %u%.170s",e->sequence,long_messages?" | LONG TOKEN ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 followed by a complete multiline response that must wrap and remain readable at large text sizes.":"");return true;}
size_t console_controller_window(uint32_t *newest){*newest=console_controller_latest_sequence();return entries;}
static bool add_during_read;
static bool console_touch_down;
static lv_point_t console_touch;
static void read_console_touch(lv_indev_t *input,lv_indev_data_t *data)
{
 (void)input;data->state=console_touch_down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
 data->point=console_touch;
}
static unsigned sequence_reads;
bool console_controller_get_sequence(uint32_t seq,console_entry_t *e){
 sequence_reads++;
 if(add_during_read){add_during_read=false;++sequence;}
 return seq && console_controller_get(console_sequence_distance(console_controller_latest_sequence(),seq),e);
}
void console_controller_clear(void){entries=0;sequence++;}
size_t console_controller_history_count(void){return 2;}
bool console_controller_history_get(size_t i,char *o,size_t n){if(history_hook){void(*hook)(void)=history_hook;history_hook=NULL;hook();}if(i>=2)return false;snprintf(o,n,"%s",i?"M105":"STATUS");return true;}
void console_controller_add_command(const char *c){(void)c;sequence++;if(log_hook){void(*hook)(void)=log_hook;log_hook=NULL;hook();}}
void console_controller_add(console_entry_type_t t,const char *f,...){(void)t;(void)f;sequence++;if(error_hook){void(*hook)(void)=error_hook;error_hook=NULL;hook();}}
static bool send(const char *command){sends++;snprintf(sent,sizeof(sent),"%s",command);if(send_hook)send_hook();return accept;}
static unsigned timer_count(void){unsigned count=0;for(lv_timer_t*t=lv_timer_get_next(NULL);t;t=lv_timer_get_next(t))count++;return count;}
static void reenter_send(void){send_command_cb(NULL);open_command_cb(NULL);history_prev_cb(NULL);ui_console_show(send);}
static void retire_send(void){lv_obj_delete(s_command_popup);}
static void retire_root_send(void){lv_obj_delete(s_root);}
static void switch_send(void){generation++;}
static void clear_sender(void){s_command_callback=NULL;}
static void click(lv_obj_t *b){lv_obj_send_event(b,LV_EVENT_CLICKED,NULL);}
static void inside(lv_obj_t *c,lv_obj_t *p){lv_area_t a,b;lv_obj_get_coords(c,&a);lv_obj_get_coords(p,&b);if(a.x1<b.x1||a.x2>b.x2||a.y1<b.y1||a.y2>b.y2){fprintf(stderr,"outside %d,%d..%d,%d vs %d,%d..%d,%d\n",a.x1,a.y1,a.x2,a.y2,b.x1,b.y1,b.x2,b.y2);abort();}}
static void same(lv_obj_t *label,const char *expected){assert(!strcmp(lv_textarea_get_text(label),expected));}
static void frame(lv_obj_t *button)
{
 lv_obj_update_layout(button);
 lv_area_t base,current;lv_obj_get_coords(button,&base);
 lv_state_t original=lv_obj_get_state(button);
 int width=lv_obj_get_style_border_width(button,0),radius=lv_obj_get_style_radius(button,0);
 lv_state_t states[]={LV_STATE_PRESSED,LV_STATE_FOCUSED|LV_STATE_PRESSED,LV_STATE_CHECKED|LV_STATE_PRESSED,LV_STATE_FOCUS_KEY|LV_STATE_FOCUSED,LV_STATE_DISABLED,LV_STATE_DISABLED|LV_STATE_PRESSED|LV_STATE_FOCUS_KEY};
 for(unsigned i=0;i<6;i++){
  lv_obj_remove_state(button,LV_STATE_ANY);lv_obj_add_state(button,original|states[i]);
  lv_obj_update_layout(button);lv_obj_get_coords(button,&current);
  assert(!memcmp(&base,&current,sizeof(base)));
  assert(!lv_obj_get_style_transform_width(button,0)&&!lv_obj_get_style_transform_height(button,0)&&!lv_obj_get_style_translate_y(button,0));
  int expected_width=width;lv_style_value_t checked_width;
  if((lv_obj_get_state(button)&LV_STATE_CHECKED)&&lv_obj_get_local_style_prop(button,LV_STYLE_BORDER_WIDTH,&checked_width,LV_STATE_CHECKED)==LV_STYLE_RES_FOUND)expected_width=checked_width.num;
  assert(lv_obj_get_style_border_width(button,0)==expected_width&&lv_obj_get_style_radius(button,0)==radius);
  if((states[i]&LV_STATE_FOCUS_KEY)&&!(states[i]&LV_STATE_DISABLED))assert(lv_obj_get_style_outline_width(button,0)==2);
  else assert(!lv_obj_get_style_outline_width(button,0));
 }
 lv_obj_remove_state(button,LV_STATE_ANY);lv_obj_add_state(button,original);
}
static void buttons(lv_obj_t *parent){for(unsigned i=0;i<lv_obj_get_child_count(parent);i++){lv_obj_t *child=lv_obj_get_child(parent,i);if(lv_obj_check_type(child,&lv_button_class)){inside(child,parent);frame(child);for(unsigned j=0;j<lv_obj_get_child_count(child);j++)if(lv_obj_check_type(lv_obj_get_child(child,j),&lv_label_class)){inside(lv_obj_get_child(child,j),child);assert(lv_obj_get_height(lv_obj_get_child(child,j))<=lv_obj_get_style_text_font(lv_obj_get_child(child,j),0)->line_height);}}}}
static void page_bounds(void){lv_obj_update_layout(s_root);inside(s_root,lv_screen_active());for(unsigned i=0;i<lv_obj_get_child_count(s_root);i++)inside(lv_obj_get_child(s_root,i),s_root);buttons(s_filters);buttons(s_footer);assert(lv_obj_get_height(s_output)>32);}
static void popup_bounds(lv_obj_t *popup){lv_obj_update_layout(popup);inside(popup,lv_screen_active());for(unsigned i=0;i<lv_obj_get_child_count(popup);i++){lv_obj_t *c=lv_obj_get_child(popup,i);inside(c,popup);buttons(c);}lv_obj_t *input=popup==s_command_popup?s_command_input:s_search_input;assert(input&&lv_obj_get_height(input)==56);lv_obj_t *keys=NULL;for(unsigned i=0;i<lv_obj_get_child_count(popup);i++){lv_obj_t *child=lv_obj_get_child(popup,i);if(lv_obj_check_type(child,&lv_keyboard_class))keys=child;}assert(keys && lv_obj_get_height(keys)>=96&&lv_obj_get_height(keys)<=200);keyboard_layout_check(popup,keys,input);int stroke=lv_obj_get_style_border_width(keys,LV_PART_ITEMS),radius=lv_obj_get_style_radius(keys,LV_PART_ITEMS);lv_obj_add_state(keys,LV_STATE_PRESSED);assert(stroke==lv_obj_get_style_border_width(keys,LV_PART_ITEMS)&&radius==lv_obj_get_style_radius(keys,LV_PART_ITEMS));assert(!lv_obj_get_style_transform_width(keys,LV_PART_ITEMS)&&!lv_obj_get_style_transform_height(keys,LV_PART_ITEMS));lv_obj_remove_state(keys,LV_STATE_PRESSED);}
static uint16_t raster[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){uint16_t *v=(uint16_t *)p;for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++)raster[y*1024+x]=*v++;lv_display_flush_ready(d);}
static void invalidated(lv_event_t *e){(void)e;invalidations++;}
static void capture(const char *name){const char *folder=getenv("CONSOLE_SCREENSHOTS");if(!folder||lv_display_get_horizontal_resolution(NULL)!=1024||ui_theme_get_density()!=1||!ui_theme_get_accessibility().large_text)return;lv_refr_now(NULL);char path[512];snprintf(path,sizeof(path),"%s/%s-theme%u.ppm",folder,name,(unsigned)ui_theme_get_active());FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n1024 600\n255\n");for(unsigned i=0;i<1024*600;i++){uint16_t v=raster[i];unsigned char c[3]={(v>>11)*255/31,((v>>5)&63)*255/63,(v&31)*255/31};fwrite(c,1,3,f);}fclose(f);}
static void press_catalog(void){
 for(unsigned kind=0;kind<=UI_BUTTON_OUTLINED;kind++){lv_obj_t *b=ui_button_create(lv_screen_active(),kind,"ACTION");lv_obj_set_size(b,140,48);frame(b);ui_button_apply_kind(b,UI_BUTTON_DANGER);frame(b);lv_obj_delete(b);}
 for(unsigned kind=0;kind<=UI_STATUS_ACTIVE;kind++){lv_obj_t *b=lv_button_create(lv_screen_active());ui_apply_button_status_style(b,kind);lv_obj_set_size(b,140,48);frame(b);lv_obj_delete(b);}
 lv_obj_t *b=ui_create_operator_nav_button(lv_screen_active(),8,8,156,52,LV_SYMBOL_HOME,"Dashboard");frame(b);lv_obj_delete(b);
 b=studio_action(lv_screen_active(),"Studio",8,8,156,52,NULL,NULL);frame(b);lv_obj_delete(b);
 b=ui_theme_preview_create(lv_screen_active(),ui_theme_get_active(),false,0,0,300,240,NULL,NULL);frame(b);lv_obj_delete(b);
 b=ui_theme_preview_create(lv_screen_active(),ui_theme_get_active(),true,0,0,300,240,NULL,NULL);frame(b);lv_obj_delete(b);
 b=lv_obj_create(lv_screen_active());ui_apply_surface_role(b,UI_SURFACE_LIST_ROW);int stroke=lv_obj_get_style_border_width(b,0);lv_obj_add_state(b,LV_STATE_PRESSED);assert(lv_obj_get_style_border_width(b,0)==stroke&&!lv_obj_get_style_transform_width(b,0)&&!lv_obj_get_style_transform_height(b,0));lv_obj_delete(b);
}
int main(void){lv_init();lv_display_t *d=lv_display_create(1024,600);static uint8_t pixels[1024*50*2];lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);lv_display_add_event_cb(d,invalidated,LV_EVENT_INVALIDATE_AREA,NULL);
 for(unsigned high_contrast=0;high_contrast<2;high_contrast++)for(unsigned theme=0;theme<5;theme++)for(unsigned density=0;density<3;density++)for(unsigned large=0;large<2;large++)for(unsigned narrow=0;narrow<3;narrow++){
  lv_display_set_resolution(d,(int[]){1024,640,480}[narrow],narrow==2?400:600);ui_theme_set_active(theme);ui_theme_set_density(density);ui_theme_set_accessibility((ui_accessibility_t){.large_text=large,.reduced_motion=high_contrast,.high_contrast=high_contrast});state=(moonraker_state_t){.moonraker_ok=true,.live_data_ok=true};generation++;send_hook=NULL;entries=64;sequence=64;sends=0;accept=true;long_messages=true;s_query[0]=0;s_filter=CONSOLE_FILTER_ALL;s_hide_temperatures=false;s_follow=true;
  unsigned baseline_timers=timer_count();ui_console_show(send);page_bounds();
  assert(lv_obj_get_scrollbar_mode(s_output)==LV_SCROLLBAR_MODE_OFF);
  if(ui_theme_is_studio()){
   assert(lv_obj_get_style_radius(s_output,0)==0 && lv_obj_get_style_shadow_width(s_output,0)==0);
   assert(lv_obj_get_style_border_side(s_output,0)==(LV_BORDER_SIDE_TOP|LV_BORDER_SIDE_BOTTOM));
   assert(lv_color_eq(lv_obj_get_style_border_color(s_output,0),UI_BORDER));
  }
  assert(!lv_obj_has_state(s_temperature_button,LV_STATE_CHECKED));
  click(s_temperature_button);assert(s_hide_temperatures && lv_obj_has_state(s_temperature_button,LV_STATE_CHECKED));
  assert(!strcmp(lv_label_get_text(s_temperature_label),"Show temps"));
  click(s_temperature_button);assert(!s_hide_temperatures && !lv_obj_has_state(s_temperature_button,LV_STATE_CHECKED));
  assert(!strcmp(lv_label_get_text(s_temperature_label),"Hide temps"));
  assert(!strcmp(lv_label_get_text(s_search_label),"Search"));
  assert(s_rows->rows[63]);assert(lv_label_get_long_mode(s_rows->rows[0])==LV_LABEL_LONG_WRAP);assert(lv_obj_get_height(s_rows->rows[0])>UI_FONT_CAPTION->line_height);capture("console");
  lv_obj_t *first=s_rows->rows[0];s_follow=false;lv_obj_scroll_to_y(s_output,200,LV_ANIM_OFF);lv_obj_update_layout(s_root);int scroll=lv_obj_get_scroll_y(s_output);rebuild_output();assert(scroll==lv_obj_get_scroll_y(s_output)&&s_rows->rows[0]==first);
  uint32_t anchor=0;int anchor_y=0;lv_area_t vp;lv_obj_get_coords(s_output,&vp);
  for(unsigned i=0;i<64;i++){lv_area_t a;lv_obj_get_coords(s_rows->rows[i],&a);if(a.y2>=vp.y1){anchor=s_row_sequence[i];anchor_y=a.y1;break;}}
  sequence++;rebuild_output();bool retained=false;for(unsigned i=0;i<64;i++)if(s_row_sequence[i]==anchor){lv_area_t a;lv_obj_get_coords(s_rows->rows[i],&a);assert(a.y1==anchor_y);retained=true;break;}assert(retained);sequence=64;rebuild_output();
  lv_obj_send_event(s_output,LV_EVENT_SCROLL_BEGIN,NULL);assert(!s_follow);follow_cb(NULL);assert(s_follow);s_follow=false;
  s_filter=CONSOLE_FILTER_ERRORS;rebuild_output();assert(!strcmp(lv_label_get_text(s_filter_count),"32 / 64"));s_filter=CONSOLE_FILTER_ALL;strcpy(s_query,"Message 64");rebuild_output();assert(!strcmp(lv_label_get_text(s_filter_count),"1 / 64"));s_query[0]=0;rebuild_output();
  lv_refr_now(d);invalidations=0;for(unsigned i=0;i<100;i++)refresh_timer_cb(NULL);assert(!invalidations);
  click(s_command_button);assert(s_command_popup);popup_bounds(s_command_popup);capture("console-command");history_prev_cb(NULL);same(s_command_input,"STATUS");history_prev_cb(NULL);same(s_command_input,"M105");history_next_cb(NULL);same(s_command_input,"STATUS");history_next_cb(NULL);same(s_command_input,"");
  lv_textarea_set_text(s_command_input,"  STATUS  ");generation++;send_command_cb(NULL);assert(!sends&&s_command_popup);assert(strstr(lv_label_get_text(s_command_feedback),"Printer changed"));close_command_popup();open_command_cb(NULL);lv_textarea_set_text(s_command_input,"STATUS");state.moonraker_ok=false;send_command_cb(NULL);assert(!sends);state.moonraker_ok=true;accept=false;send_command_cb(NULL);assert(sends==1&&s_command_popup);same(s_command_input,"STATUS");assert(strstr(lv_label_get_text(s_command_feedback),"Send failed"));lv_obj_update_layout(s_command_popup);inside(s_command_feedback,ui_form_body(s_command_popup));lv_textarea_set_text(s_command_input,"STATUS");lv_obj_update_layout(s_command_popup);inside(s_command_input,ui_form_body(s_command_popup));accept=true;send_hook=reenter_send;send_command_cb(NULL);send_hook=NULL;assert(sends==2&&!s_command_popup&&!strcmp(sent,"STATUS"));
  search_cb(NULL);popup_bounds(s_search_popup);lv_textarea_set_text(s_search_input,"Message 64");search_done_cb(NULL);assert(!strcmp(s_query,"Message 64")&&!s_search_popup);
  lv_obj_t *search_button=lv_obj_get_parent(s_search_label);
  assert(!strcmp(lv_label_get_text(s_search_label),"Search") && lv_obj_has_state(search_button,LV_STATE_CHECKED));
  lv_style_value_t checked_fill;
  assert(lv_obj_get_local_style_prop(search_button,LV_STYLE_BG_COLOR,&checked_fill,LV_STATE_CHECKED)==LV_STYLE_RES_FOUND && lv_color_eq(checked_fill.color,UI_CONTROL));search_cb(NULL);lv_obj_delete(s_search_popup);assert(!s_search_popup&&!s_search_input);
  open_command_cb(NULL);lv_obj_delete(s_command_popup);assert(!s_command_popup&&!s_command_input&&!s_command_send);state.moonraker_ok=false;update_connection();assert(lv_obj_has_state(s_command_button,LV_STATE_DISABLED));open_command_cb(NULL);assert(!s_command_popup);state.moonraker_ok=true;update_connection();
  open_command_cb(NULL);
  char long_command[CONSOLE_COMMAND_MAX+2];memset(long_command,'A',sizeof(long_command)-1);long_command[sizeof(long_command)-1]=0;
  unsigned send_count=sends;
  lv_textarea_set_text(s_command_input,long_command);send_command_cb(NULL);
  assert(sends==send_count&&s_command_popup&&strstr(lv_label_get_text(s_command_feedback),"256 bytes"));same(s_command_input,long_command);
  for(size_t i=0;i<CONSOLE_COMMAND_MAX;i+=2){long_command[i]=(char)0xc3;long_command[i+1]=(char)0xa9;}
  lv_textarea_set_text(s_command_input,long_command);send_command_cb(NULL);
  assert(sends==send_count&&s_command_popup);same(s_command_input,long_command);
  long_command[CONSOLE_COMMAND_MAX]=0;lv_textarea_set_text(s_command_input,long_command);send_command_cb(NULL);
  assert(sends==send_count+1&&!s_command_popup&&!strcmp(sent,long_command));
  state.live_data_ok=false;strcpy(state.printer_state,"startup");update_connection();
  assert(strstr(lv_label_get_text(s_connection),"Waiting for Klipper"));
  strcpy(state.printer_state,"shutdown");update_connection();
  assert(strstr(lv_label_get_text(s_connection),"Klipper shutdown"));
  strcpy(state.printer_state,"error");update_connection();
  assert(strstr(lv_label_get_text(s_connection),"Klipper error"));
  open_command_cb(NULL);assert(s_command_popup);lv_textarea_set_text(s_command_input,"RESTART");send_command_cb(NULL);assert(!s_command_popup&&!strcmp(sent,"RESTART"));reset_filters_cb(NULL);
  open_command_cb(NULL);lv_textarea_set_text(s_command_input,"  STATUS  ");lv_obj_t*editor=s_command_popup;open_command_cb(NULL);assert(s_command_popup==editor&&!strcmp(lv_textarea_get_text(s_command_input),"  STATUS  "));unsigned before=sends;send_hook=retire_send;send_command_cb(NULL);send_hook=NULL;assert(sends==before+1&&!s_command_popup&&!s_command_feedback&&!s_command_send);
  open_command_cb(NULL);lv_textarea_set_text(s_command_input,"STATUS");before=sends;send_hook=switch_send;send_command_cb(NULL);send_hook=NULL;assert(sends==before+1&&s_command_popup);send_command_cb(NULL);assert(sends==before+1);close_command_popup();
  for(unsigned i=0;i<10;i++){
   search_cb(NULL);lv_textarea_set_text(s_search_input,"draft");lv_obj_t*search=s_search_popup;search_cb(NULL);assert(search==s_search_popup&&!strcmp(lv_textarea_get_text(s_search_input),"draft"));lv_obj_delete(s_search_popup);search_done_cb(NULL);assert(!s_search_popup&&!s_search_input);
   open_command_cb(NULL);lv_obj_delete(s_command_popup);send_command_cb(NULL);history_prev_cb(NULL);history_next_cb(NULL);assert(!s_command_popup&&!s_command_input&&!s_command_feedback&&!s_command_keyboard);
  }
  clear_cb(NULL);assert(!strcmp(lv_label_get_text(s_filter_count),"0 / 0"));
  open_command_cb(NULL);lv_textarea_set_text(s_command_input,"RESTART");search_cb(NULL);before=sends;send_hook=retire_root_send;send_command_cb(NULL);send_hook=NULL;assert(sends==before+1&&!s_root&&!s_command_popup&&!s_search_popup&&!s_refresh_timer&&timer_count()==baseline_timers);
  send_command_cb(NULL);history_prev_cb(NULL);history_next_cb(NULL);search_done_cb(NULL);open_command_cb(NULL);search_cb(NULL);reset_filters_cb(NULL);filter_cb(NULL);temperature_cb(NULL);follow_cb(NULL);clear_cb(NULL);refresh_timer_cb(NULL);keyboard_event_cb(NULL);search_keyboard_cb(NULL);assert(!s_root&&!s_command_popup&&!s_search_popup);
  for(unsigned i=0;i<5;i++){ui_console_show(send);open_command_cb(NULL);search_cb(NULL);lv_obj_delete(s_root);assert(!s_root&&!s_output&&!s_rows->rows[0]&&!s_command_popup&&!s_search_popup&&!s_refresh_timer&&timer_count()==baseline_timers);}
  ui_console_show(send);open_command_cb(NULL);lv_textarea_set_text(s_command_input,"STATUS");before=sends;log_hook=retire_root_send;send_command_cb(NULL);assert(sends==before&&!s_root&&!s_command_dispatching);
  ui_console_show(send);open_command_cb(NULL);lv_textarea_set_text(s_command_input,"STATUS");before=sends;log_hook=clear_sender;send_command_cb(NULL);assert(sends==before+1&&!s_command_popup);
  ui_console_show(send);open_command_cb(NULL);lv_textarea_set_text(s_command_input,"STATUS");accept=false;before=sends;error_hook=retire_root_send;send_command_cb(NULL);assert(sends==before+1&&!s_root&&!s_command_dispatching);accept=true;
  ui_console_show(send);open_command_cb(NULL);history_hook=retire_send;history_prev_cb(NULL);assert(!s_command_popup&&!s_command_input);
  open_command_cb(NULL);before=sends;lv_obj_delete(s_command_input);assert(!s_command_input&&lv_keyboard_get_textarea(s_command_keyboard)==NULL);update_connection();assert(lv_obj_has_state(s_command_send,LV_STATE_DISABLED));send_command_cb(NULL);assert(sends==before);close_command_popup();
  search_cb(NULL);lv_obj_delete(s_search_input);assert(!s_search_input&&lv_keyboard_get_textarea(s_search_keyboard)==NULL);search_done_cb(NULL);close_search_popup();
  ui_console_hide();assert(!s_root&&!s_refresh_timer&&!lv_obj_get_child_count(lv_layer_top()));press_catalog();
 }
 state=(moonraker_state_t){.moonraker_ok=true,.live_data_ok=true};
 unsigned before=sends, baseline=timer_count();
 reject_console_timer=true;ui_console_show(send);reject_console_timer=false;
 assert(s_root&&!s_refresh_timer&&strstr(lv_label_get_text(s_connection),"Reopen Console"));
 assert(lv_obj_has_state(s_command_button,LV_STATE_DISABLED));
 open_command_cb(NULL);send_command_cb(NULL);assert(!s_command_popup&&sends==before);
 reset_filters_cb(NULL);assert(s_output);
 ui_console_hide();assert(timer_count()==baseline);
 ui_console_show(send);assert(s_refresh_timer&&!lv_obj_has_state(s_command_button,LV_STATE_DISABLED));
 open_command_cb(NULL);assert(s_command_popup);lv_textarea_set_text(s_command_input,"STATUS");
 send_command_cb(NULL);assert(sends==before+1);
 ui_console_hide();assert(timer_count()==baseline);
 entries=sequence=CONSOLE_LOG_CAPACITY;s_filter=CONSOLE_FILTER_ALL;s_query[0]=0;
 s_hide_temperatures=false;s_follow=true;ui_console_show(send);
 assert(s_load.pending&&!lv_obj_get_child_count(s_output));
 lv_refr_now(d); /* The page can paint before it creates any history labels. */
 assert(s_load.pending&&!lv_obj_get_child_count(s_output));
 lv_tick_inc(CONSOLE_LOAD_MS);lv_timer_handler();
 assert(s_load.pending&&s_load.visible==CONSOLE_LOAD_ROWS);
 assert(s_row_sequence[0]==CONSOLE_LOG_CAPACITY-CONSOLE_LOAD_ROWS+1);
 assert(s_row_sequence[CONSOLE_LOAD_ROWS-1]==CONSOLE_LOG_CAPACITY);
 lv_obj_t *newest_row=s_rows->rows[CONSOLE_LOAD_ROWS-1];
 s_follow=false;
 lv_area_t vp, anchor_area;
 lv_obj_get_coords(s_output,&vp);
 size_t i=0;
 do {lv_obj_get_coords(s_rows->rows[i++],&anchor_area);} while(i<CONSOLE_LOAD_ROWS&&anchor_area.y2<vp.y1);
 assert(anchor_area.y2>=vp.y1);
 lv_obj_t *anchor_row=s_rows->rows[i-1];
 int32_t anchor_y=anchor_area.y1;
 refresh_timer_cb(s_refresh_timer);
 lv_obj_get_coords(anchor_row,&anchor_area);
 assert(anchor_area.y1==anchor_y);
 while(s_load.pending)refresh_timer_cb(s_refresh_timer);
 assert(s_rows->rows[CONSOLE_LOG_CAPACITY-1]==newest_row);
 for(size_t i=0;i<CONSOLE_LOG_CAPACITY;i++){
  assert(s_row_sequence[i]==i+1);
  assert(lv_obj_get_child(s_output,(int32_t)i)==s_rows->rows[i]);
 }
 ui_console_hide();s_follow=false;ui_console_show(send);
 refresh_timer_cb(s_refresh_timer);
 assert(s_load.pending&&s_row_sequence[0]==1&&s_row_sequence[CONSOLE_LOAD_ROWS-1]==CONSOLE_LOAD_ROWS);
 ui_console_hide();assert(!s_load.pending&&!s_refresh_timer&&timer_count()==baseline);
 ui_console_show(send);
 while(s_load.pending)refresh_timer_cb(s_refresh_timer);
 assert(s_row_sequence[0]==1&&s_row_sequence[CONSOLE_LOG_CAPACITY-1]==CONSOLE_LOG_CAPACITY);
 snprintf(s_query,sizeof(s_query),"Message 1");rebuild_output();
 assert(s_row_sequence[0]==1&&strstr(lv_label_get_text(s_rows->rows[0]),"Message 1"));
 s_query[0]=0;add_during_read=true;rebuild_output();
 assert(s_rendered_sequence==CONSOLE_LOG_CAPACITY);
 assert(s_row_sequence[0]==2&&s_row_sequence[CONSOLE_LOG_CAPACITY-2]==CONSOLE_LOG_CAPACITY);
 refresh_timer_cb(NULL);
 assert(s_row_sequence[0]==2&&s_row_sequence[CONSOLE_LOG_CAPACITY-1]==CONSOLE_LOG_CAPACITY+1);
 lv_obj_t *survivor=s_rows->rows[40];
 uint32_t survivor_id=s_row_sequence[40];
 unsigned reads=sequence_reads;
 sequence+=3;refresh_timer_cb(NULL);
 assert(sequence_reads==reads+3);
 assert(s_rows->rows[37]==survivor && s_row_sequence[37]==survivor_id);
  assert(s_visible_count==CONSOLE_LOG_CAPACITY && s_row_sequence[CONSOLE_LOG_CAPACITY-1]==sequence);
  /* A large burst must catch up over several ticks, preserving surviving
   * labels and reusing the retired ones rather than rebuilding history. */
  survivor=s_rows->rows[130];survivor_id=s_row_sequence[130];
  const size_t burst=90;
  sequence+=burst;reads=sequence_reads;
  refresh_timer_cb(NULL);
  assert(sequence_reads-reads<=CONSOLE_LOAD_READS&&s_rendered_sequence!=sequence);
  assert(!strcmp(lv_label_get_text(s_filter_count),"Updating..."));
  for(unsigned tick=0;tick<2*CONSOLE_LOG_CAPACITY&&s_rendered_sequence!=sequence;tick++){
   reads=sequence_reads;refresh_timer_cb(NULL);
   assert(sequence_reads-reads<=CONSOLE_LOAD_READS);
   assert(lv_obj_get_child_count(s_output)==CONSOLE_LOG_CAPACITY);
  }
  assert(s_rendered_sequence==sequence&&s_visible_count==CONSOLE_LOG_CAPACITY);
  assert(s_rows->rows[130-burst]==survivor&&s_row_sequence[130-burst]==survivor_id);
  for(size_t j=0;j<s_visible_count;j++)assert(s_row_sequence[j]==sequence-CONSOLE_LOG_CAPACITY+1+j);

  /* Falling more than one ring behind skips evicted entries. A later burst
   * can arrive during catch-up without duplicating retained entries. */
  sequence+=2*CONSOLE_LOG_CAPACITY;
  refresh_timer_cb(NULL);
  assert(s_rendered_sequence!=sequence&&s_visible_count==CONSOLE_LOG_CAPACITY-CONSOLE_LOAD_ROWS);
  sequence+=17;
  for(unsigned tick=0;tick<2*CONSOLE_LOG_CAPACITY&&s_rendered_sequence!=sequence;tick++){
   reads=sequence_reads;refresh_timer_cb(NULL);
   assert(sequence_reads-reads<=CONSOLE_LOAD_READS);
  }
  assert(s_rendered_sequence==sequence&&s_visible_count==CONSOLE_LOG_CAPACITY);
  for(size_t j=0;j<s_visible_count;j++)assert(s_row_sequence[j]==sequence-CONSOLE_LOG_CAPACITY+1+j);

  /* A sparse search still limits scans, even when none of the new
   * entries needs a label. */
  strcpy(s_query,"nothing matches this");rebuild_output();
  assert(!s_visible_count);
  sequence+=120;reads=sequence_reads;
  refresh_timer_cb(NULL);
  assert(sequence_reads-reads==CONSOLE_LOAD_READS&&s_rendered_sequence!=sequence&&!s_visible_count);
  for(unsigned tick=0;tick<4&&s_rendered_sequence!=sequence;tick++)refresh_timer_cb(NULL);
  assert(s_rendered_sequence==sequence&&!s_visible_count);
  assert(!strcmp(lv_label_get_text(s_filter_count),"0 / 256"));
  s_query[0]=0;rebuild_output();

  /* Filtered live rows must append in order despite previously hidden labels. */
 s_filter=CONSOLE_FILTER_ERRORS;rebuild_output();
 reads=sequence_reads;sequence+=2;refresh_timer_cb(NULL);
 assert(sequence_reads==reads+2);
 for(size_t j=1;j<s_visible_count;j++){
  assert(s_row_sequence[j]>s_row_sequence[j-1]);
  assert(lv_obj_get_index(s_rows->rows[j])>lv_obj_get_index(s_rows->rows[j-1]));
 }
 s_filter=CONSOLE_FILTER_ALL;rebuild_output();
 lv_obj_scroll_to_y(s_output,100,LV_ANIM_OFF);lv_obj_update_layout(s_output);
 lv_obj_get_coords(s_output,&vp);
 lv_indev_t *touch=lv_indev_create();lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);
 lv_indev_set_read_cb(touch,read_console_touch);lv_indev_set_scroll_limit(touch,2);
 lv_indev_set_scroll_throw(touch,0);
 console_touch=(lv_point_t){(vp.x1+vp.x2)/2,vp.y2-5};console_touch_down=true;
 lv_indev_read(touch);
 for(int step=0;step<4;step++){console_touch.y-=8;lv_indev_read(touch);}
 assert(lv_obj_is_scrolling(s_output));
 reads=sequence_reads;sequence++;refresh_timer_cb(NULL);
 assert(sequence_reads==reads&&s_rendered_sequence==sequence-1);
 console_touch_down=false;lv_indev_read(touch);
 lv_anim_delete(touch,NULL);lv_indev_delete(touch);
 refresh_timer_cb(NULL);assert(sequence_reads==reads+1&&s_rendered_sequence==sequence);

 temperature_rows=true;entries=3;sequence+=3;rebuild_output();
 assert(!strcmp(lv_label_get_text(s_filter_count),"3 / 3"));
 assert(strstr(lv_label_get_text(s_rows->rows[1]),"chamber_sensor"));
 click(s_temperature_button);
 assert(!strcmp(lv_label_get_text(s_filter_count),"1 / 3"));
 assert(s_row_sequence[0]==sequence-2);
 assert(lv_obj_has_flag(s_rows->rows[1],LV_OBJ_FLAG_HIDDEN));
 click(s_temperature_button);
 assert(!strcmp(lv_label_get_text(s_filter_count),"3 / 3"));
 assert(!lv_obj_has_flag(s_rows->rows[1],LV_OBJ_FLAG_HIDDEN));
 assert(strstr(lv_label_get_text(s_rows->rows[1]),"chamber_sensor"));
  click(s_temperature_button);reset_filters_cb(NULL);
  assert(!s_hide_temperatures&&!strcmp(lv_label_get_text(s_filter_count),"3 / 3"));

  temperature_rows=false;entries=64;sequence=UINT32_MAX-5;rebuild_output();
  survivor=s_rows->rows[48];survivor_id=s_row_sequence[48];
  sequence=20;
  for(unsigned tick=0;tick<8&&s_rendered_sequence!=sequence;tick++)refresh_timer_cb(NULL);
  assert(s_rendered_sequence==sequence&&s_visible_count==entries);
  assert(s_rows->rows[48-25]==survivor&&s_row_sequence[48-25]==survivor_id);
  for(size_t j=0;j<entries;j++)assert(s_row_sequence[j]==console_sequence_at(sequence,entries-1-j));

  reads=sequence_reads;
  open_command_cb(NULL);assert(s_command_popup);
  lv_textarea_set_text(s_command_input,"STATUS");
  send_command_cb(NULL);
  assert(!s_command_popup&&sequence_reads==reads+1&&s_rendered_sequence==sequence);

  sequence+=100;refresh_timer_cb(NULL);
  assert(s_rendered_sequence!=sequence);
  clear_cb(NULL);
  assert(!s_visible_count&&!strcmp(lv_label_get_text(s_filter_count),"0 / 0"));
  reads=sequence_reads;refresh_timer_cb(NULL);assert(sequence_reads==reads);

 ui_console_hide();
 lv_display_delete(d);lv_deinit();puts("PASS: Console layouts/history/filters/editor, owner/offline send guards, rejection retention, reentrant send, timer-balanced external deletion, stale callbacks, no-op refresh and pressed/focused/checked/disabled button frames across themes/densities/text sizes/viewports");return 0;}
