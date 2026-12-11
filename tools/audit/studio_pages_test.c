#include "ui_printer_toolhead.h"
/* Real LVGL layouts and page lifecycle; fixtures replace printer transport. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "custom_theme.h"
#include "moonraker.h"
#include "moonraker_config_controller.h"
#include "ui_toast.h"
#include "console_controller.h"
#include "macro_controller.h"
#include "device_catalog_controller.h"
#include "ui_devices_live_values.h"
#include "ui_popup.h"
bool custom_theme_color_override(uint32_t a,uint32_t b,uint32_t c,uint32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
static bool custom_tokens;
bool custom_theme_metric_override(int32_t a,int32_t b,int32_t c,int32_t *d){(void)a;(void)b;if(custom_tokens){*d=c+2;return true;}(void)d;return false;}
bool custom_theme_accent_override(uint8_t a,uint32_t *b){(void)a;(void)b;return false;}
bool custom_theme_surface_opacity(uint8_t *a){(void)a;return false;}
static moonraker_state_t state;
void moonraker_state_snapshot(moonraker_state_t *s){*s=state;}
uint32_t moonraker_config_generation(void){return 1;}
void ui_toast_show(ui_status_kind_t k,const char *t,const char *d){(void)k;(void)t;(void)d;}
static size_t entries=64;
size_t console_controller_count(void){return entries;}
uint32_t console_controller_latest_sequence(void){return (uint32_t)entries;}
bool console_controller_get(size_t i,console_entry_t *e){if(i>=entries)return false;memset(e,0,sizeof(*e));e->type=i%2?CONSOLE_ENTRY_ERROR:CONSOLE_ENTRY_RESPONSE;e->sequence=(uint32_t)(entries-i);snprintf(e->message,sizeof(e->message),"Message %u",(unsigned)i);return true;}
size_t console_controller_window(uint32_t *newest){*newest=console_controller_latest_sequence();return entries;}
bool console_controller_get_sequence(uint32_t seq,console_entry_t *e){
 return seq && console_controller_get(console_sequence_distance(console_controller_latest_sequence(),seq),e);
}
void console_controller_clear(void){entries=0;}
size_t console_controller_history_count(void){return 0;}
bool console_controller_history_get(size_t i,char *o,size_t n){(void)i;(void)o;(void)n;return false;}
void console_controller_add_command(const char *c){(void)c;}
void console_controller_add(console_entry_type_t t,const char *f,...){(void)t;(void)f;}

#include <stdlib.h>
#include "ui_page_layout_profile.h"
const ui_page_layout_profile_t *custom_theme_page_profile(void){static ui_page_layout_profile_t profile;if(!custom_tokens)return NULL;profile=*ui_page_layout_profile_for_theme(ui_theme_get_active());profile.files.subtitle="Custom styled job library";return &profile;}
void ui_shell_raise_topbar(void){}
void ui_shell_raise_nav(void){}

static void inside(lv_obj_t *child,lv_obj_t *parent){lv_area_t a,b;lv_obj_get_coords(child,&a);lv_obj_get_coords(parent,&b);if(!(a.x1>=b.x1 && a.x2<=b.x2 && a.y1>=b.y1 && a.y2<=b.y2)){fprintf(stderr,"outside: child %d,%d..%d,%d parent %d,%d..%d,%d\n",a.x1,a.y1,a.x2,a.y2,b.x1,b.y1,b.x2,b.y2);abort();}}

#include "ui_studio_layout.h"
static unsigned sends;
static char command[128];
static bool send_command(const char *c){sends++;snprintf(command,sizeof(command),"%s",c);return true;}
static void clicked(lv_event_t *e){(void)e;}
static void action(const char *c,lv_event_t *e){(void)e;send_command(c);}
moonraker_filament_status_t moonraker_filament_state_status(const moonraker_filament_state_t *s,size_t *p,size_t *e){(void)s;if(p)*p=1;if(e)*e=1;return MOONRAKER_FILAMENT_READY;}
static void children_inside(lv_obj_t *parent){lv_obj_update_layout(parent);for(uint32_t i=0;i<lv_obj_get_child_count(parent);i++){lv_obj_t *child=lv_obj_get_child(parent,i);if(lv_obj_has_flag(child,LV_OBJ_FLAG_HIDDEN))continue;inside(child,parent);children_inside(child);}}
static lv_obj_t *page_root(void){lv_obj_t *r=lv_obj_create(lv_screen_active());lv_obj_set_size(r,854,528);ui_apply_root_style(r);return r;}
static uint16_t raster[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){size_t w=(size_t)(a->x2-a->x1+1);for(int y=a->y1;y<=a->y2;y++)memcpy(raster+y*1024+a->x1,p+(size_t)(y-a->y1)*w*2,w*2);lv_display_flush_ready(d);}
static void snapshot(const char *name){if(ui_theme_get_density()!=UI_DENSITY_COMFORTABLE || ui_theme_get_accessibility().large_text)return;const char *dir=getenv("STUDIO_SCREENSHOTS");if(!dir)return;lv_obj_invalidate(lv_screen_active());lv_refr_now(NULL);char path[512];snprintf(path,sizeof(path),"%s/%s.ppm",dir,name);FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n1024 600\n255\n");for(size_t i=0;i<1024*600;i++){uint16_t v=raster[i];unsigned char c[3]={(v>>11)*255/31,((v>>5)&63)*255/63,(v&31)*255/31};fwrite(c,1,3,f);}fclose(f);}
#if defined(TEST_PRINTER)
#include "ui_printer_live_status.c"
#include "ui_printer.c"
static unsigned preview_opens;
void ui_preview_lightbox_show_file_object(lv_obj_t *o,const char *f){assert(o && !strcmp(f,"job.gcode"));preview_opens++;}
int moonraker_config_active_profile_index(void){return 0;}
const lv_image_dsc_t *printer_preview_cache_image(int profile,const char **file,uint32_t *revision){
 static uint16_t pixels[20*10];
 static lv_image_dsc_t image={.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RGB565,.w=20,.h=10,.stride=40},.data_size=sizeof(pixels),.data=(const uint8_t *)pixels};
 assert(profile==0);*file="job.gcode";*revision=1;return &image;
}
static void send_motion(const char *c);
static unsigned toolhead_opens;
static void open_toolhead(lv_event_t *e){(void)e;toolhead_opens++;static lv_obj_t *a,*b,*c;static double step=10;ui_printer_toolhead_show(&a,&b,&c,&step,send_motion);}
#include "ui_printer_layout.h"
#include "ui_printer_info_cards.h"
#include "ui_printer_actions.h"
static void send_motion(const char *c){(void)send_command(c);}
static lv_obj_t *find_text(lv_obj_t *root, const char *text){
 if(lv_obj_check_type(root,&lv_label_class)&&!strcmp(lv_label_get_text(root),text))return root;
 for(uint32_t i=0;i<lv_obj_get_child_count(root);i++){lv_obj_t *found=find_text(lv_obj_get_child(root,i),text);if(found)return found;}
 return NULL;
}
static void check_toolhead_offset(void){
 for(int theme=0;theme<5;theme++) {
  ui_theme_set_active((ui_theme_id_t)theme);lv_obj_t *a=NULL,*b=NULL,*c=NULL;double step=10;state.z_offset=0;
  ui_printer_toolhead_show(&a,&b,&c,&step,send_motion);
  lv_obj_t *popup=lv_obj_get_child(lv_layer_top(),-1);
  lv_obj_t *tab=find_text(popup,"Z offset");assert(tab);lv_obj_send_event(lv_obj_get_parent(tab),LV_EVENT_CLICKED,NULL);
  lv_obj_t *caption=find_text(popup,"Runtime Z offset (mm)"),*value=find_text(popup,"+0.000 mm"),*adjust=find_text(popup,"-0.05");
  assert(caption&&value&&adjust);lv_label_set_text(value,"-10.000 mm");lv_obj_update_layout(popup);
  lv_area_t ca,va,ba;lv_obj_get_coords(caption,&ca);lv_obj_get_coords(value,&va);lv_obj_get_coords(adjust,&ba);assert(ca.y2<va.y1);assert(va.y2<ba.y1);
  lv_obj_t *close=lv_obj_get_child(lv_obj_get_child(popup,-1),0);lv_obj_send_event(close,LV_EVENT_CLICKED,NULL);
  assert(lv_obj_get_child_count(lv_layer_top())==0);
 }
 ui_theme_set_active(UI_THEME_STUDIO_DARK);
}
static void check_printer_hotends(ui_printer_info_cards_t *cards)
{
 moonraker_hotend_t tools[]={{"extruder",205,210,true},{"extruder1",220,225,false},
    {"extruder2",240,245,false},{"extruder3",27,0,false}};
 lv_obj_t *card=lv_obj_get_parent(cards->nozzle);
 ui_printer_info_cards_set_hotends(cards,tools,2,true);
 assert(!strcmp(lv_label_get_text(cards->hotend_readings[1]),"T1 220.0/225.0°"));
 assert(lv_obj_has_flag(cards->nozzle,LV_OBJ_FLAG_HIDDEN));
 assert(lv_obj_has_flag(cards->hotend_readings[2],LV_OBJ_FLAG_HIDDEN));
 const lv_font_t *two_font=lv_obj_get_style_text_font(cards->hotend_readings[1],0);
 int two_height=two_font->line_height;
 if(cards->studio) {
  assert(lv_obj_get_style_text_font(cards->bed_setpoint,0)==two_font);
  assert(lv_obj_get_style_text_font(cards->nozzle_setpoint,0)==two_font);
  assert(lv_color_eq(lv_obj_get_style_text_color(cards->bed_setpoint,0),
                    lv_obj_get_style_text_color(cards->hotend_readings[1],0)));
 }
 ui_printer_info_cards_set_hotends(cards,tools,3,true);
 assert(lv_obj_has_flag(cards->hotend_readings[3],LV_OBJ_FLAG_HIDDEN));
 ui_printer_info_cards_set_hotends(cards,tools,4,true);
 int four_height=lv_obj_get_style_text_font(cards->hotend_readings[0],0)->line_height;
 assert(two_height>=four_height);
 if (cards->studio) {
  assert(two_height>four_height);
  assert(lv_obj_get_style_text_font(cards->bed,0)==ui_font_with_fallback(&ui_studio_font_48));
  assert(!strcmp(lv_label_get_text(cards->bed_setpoint),"/60.0°"));
  assert(lv_obj_has_flag(cards->nozzle_setpoint,LV_OBJ_FLAG_HIDDEN));
 }
 lv_obj_update_layout(card);children_inside(card);
 for(size_t i=0;i<4;i++){
  lv_obj_t *row=cards->hotend_readings[i];lv_point_t size;lv_area_t a,b;
  assert(!lv_obj_has_flag(row,LV_OBJ_FLAG_HIDDEN)&&!lv_obj_has_flag(row,LV_OBJ_FLAG_CLICKABLE));
  lv_obj_get_coords(row,&a);lv_obj_get_coords(cards->tools_title,&b);assert(a.y1>b.y2);
  const lv_font_t *f=lv_obj_get_style_text_font(row,0);
  lv_text_get_size(&size,lv_label_get_text(row),f,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
  assert(size.x<=lv_obj_get_width(row)&&size.y<=lv_obj_get_height(row));
 }
 assert(lv_obj_has_flag(card,LV_OBJ_FLAG_CLICKABLE));
 assert(!strcmp(lv_label_get_text(cards->hotend_readings[3]),"T3 27.0/0.0°"));
 ui_printer_info_cards_set_hotends(cards,tools,4,false);
 assert(!strcmp(lv_label_get_text(cards->hotend_readings[3]),"T3 --/--°"));
 ui_printer_info_cards_set_hotends(cards,tools,1,true);
 assert(!lv_obj_has_flag(cards->nozzle,LV_OBJ_FLAG_HIDDEN));
 assert(lv_obj_has_flag(cards->hotend_readings[1],LV_OBJ_FLAG_HIDDEN));
 assert(lv_bar_get_value(cards->progress_bar)==64);
 lv_area_t progress, bar, remaining;
 lv_obj_get_coords(cards->progress,&progress);
 lv_obj_get_coords(cards->progress_bar,&bar);
 lv_obj_get_coords(cards->remaining,&remaining);
 assert(progress.y2<bar.y1 || bar.x2<progress.x1);
 if (cards->studio) assert(remaining.y2<progress.y1);
}

static void check_progress_fit(lv_obj_t *root, ui_printer_info_cards_t *cards)
{
 ui_printer_info_cards_refresh_live(root,cards,1.0,205,210,60,60,80,3600,NULL,true,NULL);
 lv_obj_update_layout(root);
 assert(!strcmp(lv_label_get_text(cards->progress),"100%"));
 assert(lv_bar_get_value(cards->progress_bar)==100);
 lv_obj_t *value=cards->progress;
 const lv_font_t *font=lv_obj_get_style_text_font(value,0);
 lv_point_t text;
 lv_text_get_size(&text,lv_label_get_text(value),font,lv_obj_get_style_text_letter_space(value,0),
     0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
 assert(text.x<=lv_obj_get_content_width(value)&&text.y<=lv_obj_get_content_height(value));
 inside(value,lv_obj_get_parent(value));
 inside(value,lv_screen_active());
 inside(cards->progress_bar,lv_screen_active());
}

static void run(void){
 state.speed_factor=state.flow_factor=100;
 check_toolhead_offset();
 /* Reproduce the panel's Operator -> Studio navigation sequence. */
 for (int cycle=0; cycle<3; cycle++) for (int theme=UI_THEME_CLASSIC; theme<UI_THEME_STUDIO_DARK; theme++) {
  ui_theme_set_active((ui_theme_id_t)theme);
  lv_obj_t *old=page_root();lv_obj_t *old_speed,*old_flow,*old_layer,*old_filament;
  ui_printer_live_status_create(old,&old_speed,&old_flow,&old_layer,&old_filament,clicked,100,100,send_command);
  assert(s_speed_factor_slider && s_flow_factor_slider && s_speed_factor_value && s_flow_factor_value);
  lv_obj_delete(old);
  assert(!s_tuning_owner && !s_speed_factor_slider && !s_flow_factor_slider && !s_speed_factor_value && !s_flow_factor_value);
  ui_printer_live_status_refresh(NULL,NULL,NULL,NULL,NULL,0,0,100,100,0,0,true,NULL);
  ui_theme_set_active(UI_THEME_STUDIO_DARK);
  lv_obj_t *next=page_root();
  ui_printer_live_status_create(next,&old_speed,&old_flow,&old_layer,&old_filament,clicked,100,100,send_command);
  assert(!s_speed_factor_slider && !s_flow_factor_slider);
  ui_printer_live_status_refresh(next,old_speed,old_flow,old_layer,old_filament,0,0,100,100,0,0,true,NULL);
  studio_tuning_open(NULL);assert(s_speed_factor_slider && s_flow_factor_slider);
  lv_obj_delete(next);
  assert(!s_tuning_owner && !s_studio_position && !s_studio_tuning_popup && !s_speed_factor_slider && !s_flow_factor_slider);

 }
 ui_theme_set_active(UI_THEME_STUDIO_DARK);
 lv_obj_t *r=page_root();ui_printer_layout_t l;assert(ui_printer_layout_create(r,&l));
 lv_obj_t *speed,*flow,*layer,*filament;
 ui_printer_live_status_create(l.active_panel,&speed,&flow,&layer,&filament,clicked,1,1,send_command);
 ui_printer_info_cards_t cards;ui_printer_info_cards_create(l.status_panel,&cards,clicked,clicked,clicked);
 ui_printer_actions_t actions;ui_printer_actions_create(l.action_panel,&actions,clicked,open_toolhead);
 ui_printer_preview_create(l.active_panel);
 lv_obj_update_layout(l.active_panel);
 assert(lv_obj_get_width(s_preview_box)==620 && lv_obj_get_height(s_preview_box)==240);
 ui_printer_info_cards_refresh_live(r,&cards,.999,205,210,60,60,80,3600,NULL,true,NULL);
 assert(!strcmp(lv_label_get_text(cards.progress),"99%"));
 assert(lv_bar_get_value(cards.progress_bar)==99);
 assert(!strcmp(lv_label_get_text(cards.nozzle),"205.0"));
 assert(!strcmp(lv_label_get_text(cards.bed),"60.0"));
 assert(lv_obj_get_style_text_font(cards.nozzle,0)==lv_obj_get_style_text_font(cards.bed,0));
 ui_printer_info_cards_refresh_live(r,&cards,.64,205.3,-999,60.6,0,80,3600,NULL,true,NULL);
 assert(!strcmp(lv_label_get_text(cards.nozzle),"205.3"));
 assert(!strcmp(lv_label_get_text(cards.bed),"60.6"));
 assert(!strcmp(lv_label_get_text(cards.nozzle_setpoint),"/--°"));
 assert(!strcmp(lv_label_get_text(cards.bed_setpoint),"/0.0°"));
 for (int i=0;i<10;i++) {
  ui_printer_info_cards_refresh_live(r,&cards,.64,199.5+i*.1,210,59.5+i*.1,60,80,3600,NULL,true,NULL);
  assert(lv_obj_get_style_text_font(cards.nozzle,0)==ui_font_with_fallback(&ui_studio_font_48));
  assert(lv_obj_get_style_text_font(cards.bed,0)==ui_font_with_fallback(&ui_studio_font_48));
 }
 ui_printer_info_cards_refresh_live(r,&cards,.64,205,210,60,60,80,3600,NULL,false,NULL);
 assert(!strcmp(lv_label_get_text(cards.nozzle),"--"));
 assert(!strcmp(lv_label_get_text(cards.bed),"--"));
 assert(!lv_obj_has_flag(lv_obj_get_parent(cards.bed),LV_OBJ_FLAG_CLICKABLE));
 check_progress_fit(r,&cards);
 ui_printer_info_cards_refresh_live(r,&cards,.64,205,210,60,60,80,3600,NULL,true,NULL);
 check_printer_hotends(&cards);
 ui_printer_live_status_refresh(r,speed,flow,layer,filament,120,8.2,1,1,-1,336,true,NULL);
 assert(!strcmp(lv_label_get_text(layer),"-- / 336"));
 ui_printer_live_status_refresh(r,speed,flow,layer,filament,120,8.2,1,1,215,336,false,NULL);
 assert(!strcmp(lv_label_get_text(layer),"-- / --"));
 ui_printer_live_status_refresh(r,speed,flow,layer,filament,120,8.2,1,1,215,336,true,NULL);
 children_inside(r);assert(!lv_obj_has_flag(r,LV_OBJ_FLAG_SCROLLABLE));snapshot("printer-native");
 assert(lv_obj_get_y(s_studio_position)>lv_obj_get_height(s_preview_box));
 assert(!strcmp(lv_label_get_text(layer),"215 / 336"));
 assert(!strcmp(lv_label_get_text(lv_obj_get_child(actions.motion,0)),"Toolhead control"));
 unsigned before=toolhead_opens;lv_obj_send_event(actions.motion,LV_EVENT_CLICKED,NULL);assert(toolhead_opens==before+1);
 lv_obj_t *popup=lv_obj_get_child(lv_layer_top(),-1);children_inside(popup);
 lv_obj_send_event(lv_obj_get_child(lv_obj_get_child(popup,-1),0),LV_EVENT_CLICKED,NULL);
 assert(lv_obj_get_child_count(lv_layer_top())==0);
 ui_printer_preview_show("printing","job.gcode");
 assert(s_preview_image && lv_obj_has_flag(s_preview_label,LV_OBJ_FLAG_HIDDEN));
 unsigned previews=preview_opens;lv_obj_send_event(s_preview_box,LV_EVENT_CLICKED,NULL);assert(preview_opens==previews+1);
 ui_printer_preview_show("printing","different/job.gcode");
 assert(lv_obj_has_flag(s_preview_image,LV_OBJ_FLAG_HIDDEN)&&!lv_obj_has_flag(s_preview_label,LV_OBJ_FLAG_HIDDEN));
 lv_obj_send_event(s_preview_box,LV_EVENT_CLICKED,NULL);assert(preview_opens==previews+1);
 ui_printer_preview_show("paused","./job.gcode");
 assert(!lv_obj_has_flag(s_preview_image,LV_OBJ_FLAG_HIDDEN));
 lv_obj_send_event(s_preview_box,LV_EVENT_CLICKED,NULL);assert(preview_opens==previews+2);
 ui_printer_preview_show("ready","");
 lv_obj_send_event(s_preview_box,LV_EVENT_CLICKED,NULL);assert(preview_opens==previews+3);
 ui_printer_preview_destroy_refs();
 moonraker_capabilities_t caps={.discovered=true,.has_heated_bed=true,.has_part_fan=false};ui_printer_info_cards_refresh_live(r,&cards,.64,205,210,60,60,0,3600,NULL,true,&caps);assert(!lv_obj_has_state(l.status_panel,LV_STATE_DISABLED));assert(!strcmp(lv_label_get_text(cards.part_fan),"N/A"));
 studio_tuning_open(NULL);assert(s_studio_tuning_popup);studio_tuning_close(NULL);assert(!s_speed_factor_slider && !s_flow_factor_slider);studio_tuning_open(NULL);assert(s_studio_tuning_popup);children_inside(s_studio_tuning_popup);lv_obj_send_event(s_speed_factor_slider,LV_EVENT_PRESSED,NULL);lv_slider_set_value(s_speed_factor_slider,120,LV_ANIM_OFF);lv_obj_send_event(s_speed_factor_slider,LV_EVENT_RELEASED,NULL);assert(!strcmp(command,"M220 S120"));state.speed_factor=120;refresh_factor_slider(s_speed_factor_slider,s_speed_factor_value,120,&s_pending_speed_factor);lv_obj_delete(r);assert(!s_studio_position && !s_studio_tuning_popup && !s_speed_factor_slider);
 /* Render the real Operator body with its own layout and typography. The
  * application shell/header remain outside this fixture. */
 ui_theme_set_active(UI_THEME_OPERATOR);
 memset(&cards,0,sizeof(cards));
 r=page_root();assert(ui_printer_layout_create(r,&l));
 ui_printer_live_status_create(l.active_panel,&speed,&flow,&layer,&filament,clicked,100,100,send_command);
 ui_printer_info_cards_create(l.status_panel,&cards,clicked,clicked,clicked);
 ui_printer_actions_create(l.action_panel,&actions,clicked,open_toolhead);
 ui_printer_preview_create(l.active_panel);
 ui_printer_info_cards_refresh_live(r,&cards,.64,205,210,60,60,80,3600,NULL,true,NULL);
 check_printer_hotends(&cards);
 ui_printer_live_status_refresh(r,speed,flow,layer,filament,120,8.2,100,100,215,336,true,NULL);
 children_inside(r);
 snapshot("printer-operator-body-native");
 ui_printer_preview_destroy_refs();lv_obj_delete(r);
 for (int theme=UI_THEME_CLASSIC;theme<UI_THEME_STUDIO_DARK;theme++) {
  ui_theme_set_active(theme);
  r=page_root();assert(ui_printer_layout_create(r,&l));
  ui_printer_info_cards_create(l.status_panel,&cards,clicked,clicked,clicked);
  check_progress_fit(r,&cards);
  ui_printer_info_cards_refresh_live(r,&cards,.64,205,210,60,60,80,3600,NULL,true,NULL);
  check_printer_hotends(&cards);
  lv_obj_delete(r);
 }
 ui_theme_set_active(UI_THEME_STUDIO_DARK);

}
#elif defined(TEST_DRYBOX)
#include "ui_drybox_page.c"
static const char *banner(void){return "DRYBOX READY";}
static void run(void){
 ui_drybox_page_t p={0};assert(ui_drybox_page_create(&p,action,banner));
 ui_drybox_page_state_t values={.command_mask=(1U<<DRYBOX_COMMAND_COUNT)-1,.banner_text="DRYBOX ACTIVE",.air_temp=48.2,.center_temp=46.8,.humidity=18,.heater_target=50,.heater_on=true,.fan_speed=75};
 ui_drybox_page_refresh(&p,&values);children_inside(p.panel);
 assert(!lv_obj_has_flag(p.panel,LV_OBJ_FLAG_SCROLLABLE));
 if(ui_theme_is_studio()){
  assert(lv_arc_get_value(s_studio_humidity_arc)==18);
  assert(lv_obj_get_style_text_align(p.banner_label,0)==LV_TEXT_ALIGN_RIGHT);
 } else {
  lv_obj_t *unit=lv_obj_get_child(lv_obj_get_parent(p.humidity_label),2);
  lv_area_t number,unit_box,condition,bar_box;
  lv_obj_get_coords(p.humidity_label,&number);lv_obj_get_coords(unit,&unit_box);
  lv_obj_get_coords(s_humidity_condition_label,&condition);lv_obj_get_coords(s_humidity_bar,&bar_box);
  assert(number.y2<unit_box.y1 && unit_box.x2<condition.x1);
  assert(unit_box.y2<bar_box.y1 && condition.y2<bar_box.y1);
 }
 lv_obj_t *readings[]={p.air_label,p.center_label,p.heater_label,p.fan_label,p.target_label};
 for(unsigned i=0;i<5;i++){
  lv_obj_t *label=readings[i];lv_point_t size;
  lv_text_get_size(&size,lv_label_get_text(label),lv_obj_get_style_text_font(label,0),0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
  assert(size.x<=lv_obj_get_width(label));
 }
 snapshot(ui_theme_is_studio()?"drybox-native":"drybox-operator-native");
 values.humidity=100;ui_drybox_page_refresh(&p,&values);children_inside(p.panel);
 const float bad_humidity[] = {120, -1, NAN, INFINITY};
 for (size_t i=0; i<sizeof(bad_humidity)/sizeof(bad_humidity[0]); ++i) {
  values.humidity=bad_humidity[i];ui_drybox_page_refresh(&p,&values);
  assert(!strcmp(lv_label_get_text(p.humidity_label),"--.-"));
  if(ui_theme_is_studio())assert(lv_arc_get_value(s_studio_humidity_arc)==0);
 }
 values.humidity=37;ui_drybox_page_refresh(&p,&values);
 if(ui_theme_is_studio())assert(lv_arc_get_value(s_studio_humidity_arc)==37);
 values.banner_text="DRYBOX OFFLINE";ui_drybox_page_refresh(&p,&values);
 if(ui_theme_is_studio())assert(lv_arc_get_value(s_studio_humidity_arc)==0);
 for(int i=1;i<DRYBOX_PROGRAM_COUNT;i++)assert(lv_obj_has_state(s_program_buttons[i],LV_STATE_DISABLED));
 ui_drybox_page_cleanup(&p);assert(!s_studio_humidity_arc);
}
#elif defined(TEST_CONSOLE)
#include "ui_console.c"
const char *moonraker_config_active_profile_name(void){return "Workshop printer";}
static void run(void)
{
 s_query[0]=0;s_follow=true;
 ui_console_show(send_command);
 lv_obj_update_layout(s_root);
 for(unsigned i=0;i<lv_obj_get_child_count(s_root);i++)inside(lv_obj_get_child(s_root,i),s_root);
 assert(s_load.pending&&!lv_obj_get_child_count(s_output));
 for(unsigned tick=0;tick<8&&s_load.pending;tick++){
  lv_tick_inc(CONSOLE_LOAD_MS);
  lv_timer_handler();
 }
 assert(!s_load.pending&&lv_obj_get_child_count(s_output)==64&&lv_obj_has_flag(s_output,LV_OBJ_FLAG_SCROLLABLE));
 assert(strstr(lv_label_get_text(s_rows->rows[0]),"Message 63"));
 snapshot("console-native");
 strcpy(s_query,"Message 63");rebuild_output();
 assert(strstr(lv_label_get_text(s_rows->rows[0]),"Message 63"));
 ui_console_hide();assert(!s_root&&!s_output);
}
#elif defined(TEST_CALIBRATION)
#include "ui_calibration_layout.c"
static void run(void){lv_obj_t *r=page_root();ui_calibration_card_refs_t refs[4];lv_obj_t *cards[4];for(int i=0;i<4;i++)cards[i]=ui_calibration_layout_card(r,"WORKFLOW",i%2?430:20,i>1?322:126,&refs[i]);children_inside(r);assert(lv_obj_get_x(cards[1])+lv_obj_get_width(cards[1])==976);assert(lv_obj_get_y(cards[3])+lv_obj_get_height(cards[3])==424);snapshot("calibration-layout-native");lv_obj_delete(r);}
#elif defined(TEST_BED_MESH)
#include "ui_bed_mesh.c"
static bool valid_mesh,profiles_only;
static uint32_t mesh_revision;
bool bed_mesh_controller_snapshot(bed_mesh_snapshot_t *out,float *v,size_t n,bed_mesh_profile_name_t *p,size_t c){
 memset(out,0,sizeof(*out));
 if(!valid_mesh){if(profiles_only){assert(p&&c);strcpy(p[0],"saved_plate");out->profile_count=1;out->profile_names=p;return true;}return false;}assert(n>=9);
 for(unsigned i=0;i<9;i++)v[i]=((int)i-4)*.05f;
 *out=(bed_mesh_snapshot_t){.valid=true,.rows=3,.cols=3,.mesh_max_x=200,.mesh_max_y=200,.minimum=-.2,.maximum=.2,.range=.4,.values=v,.mesh_revision=mesh_revision};
 strcpy(out->profile_name,"Reference mesh");return true;
}
void ui_bed_mesh_profiles_init(lv_obj_t *owner,ui_bed_mesh_profiles_command_cb_t cb,void (*sync_mesh)(void)){(void)sync_mesh;(void)owner;(void)cb;}
void ui_bed_mesh_profiles_update(const bed_mesh_snapshot_t *mesh){(void)mesh;}
void ui_bed_mesh_profiles_show_cb(lv_event_t *e){(void)e;}
bool ui_bed_mesh_profiles_is_open(void){return false;}
void ui_bed_mesh_profiles_close(void){}
void ui_bed_mesh_profiles_refresh_availability(void){}
static void renderer_bounds(void){
 const int width=333,height=200;size_t stride=lv_draw_buf_width_to_stride(width,LV_COLOR_FORMAT_RGB565),bytes=stride*height;
 uint8_t *storage=lv_malloc(bytes+256);assert(storage);memset(storage,0xA5,bytes+256);
 lv_obj_t *canvas=lv_canvas_create(lv_screen_active());lv_canvas_set_buffer(canvas,storage+128,width,height,LV_COLOR_FORMAT_RGB565);
 ui_bed_mesh_renderer_config_t config={.canvas=canvas,.buf=(uint16_t*)(storage+128),.values=s.values,.mesh=s.mesh,.view=s.view,.zscale=20};
 /* Both square and rectangular beds fit with padding at opening zoom. */
 for(unsigned shape=0;shape<2;shape++){
  config.mesh.mesh_max_x=shape?350:200;config.mesh.mesh_max_y=shape?100:200;
  ui_bed_mesh_renderer_render(&config);
  uint16_t *pixels=(uint16_t*)(storage+128),bg=pixels[0];
  int left=width,right=0,top=height,bottom=0;
  for(int y=0;y<height;y++)for(int x=0;x<width;x++)if(pixels[y*(stride/2)+x]!=bg){
   if(x<left)left=x;
   if(x>right)right=x;
   if(y<top)top=y;
   if(y>bottom)bottom=y;
  }
  assert(left>8&&right<width-8&&top>8&&bottom<height-8&&right-left>width/3);
 }
 for(unsigned i=0;i<4;i++){
  config.view.pan_x=i%2?140:-140;config.view.pan_y=i<2?80:-80;config.view.zoom=2;
  ui_bed_mesh_renderer_render(&config);
  for(unsigned j=0;j<128;j++)assert(storage[j]==0xA5&&storage[128+bytes+j]==0xA5);
 }
 config.mesh.valid=false;ui_bed_mesh_renderer_render(&config);
 uint16_t *cleared=(uint16_t*)(storage+128);
 for(int y=0;y<height;y++)for(int x=0;x<width;x++)assert(cleared[y*(stride/2)+x]==cleared[0]);
 for(unsigned j=0;j<128;j++)assert(storage[j]==0xA5&&storage[128+bytes+j]==0xA5);
 lv_obj_delete(canvas);lv_free(storage);
}
static void mesh_confirm_capture(void)
{
 const char *dir=getenv("MESH_CONFIRM_SCREENSHOTS");
 if(!dir||ui_theme_get_density()!=UI_DENSITY_COMFORTABLE)return;
 lv_obj_invalidate(lv_screen_active());lv_refr_now(NULL);
 char path[512];snprintf(path,sizeof(path),"%s/confirm-theme%d-large%d.ppm",dir,
     ui_theme_get_active(),ui_theme_get_accessibility().large_text);
 FILE*f=fopen(path,"wb");assert(f);fprintf(f,"P6\n1024 600\n255\n");
 for(size_t i=0;i<1024*600;i++){uint16_t v=raster[i];unsigned char c[3]={(v>>11)*255/31,((v>>5)&63)*255/63,(v&31)*255/31};fwrite(c,1,3,f);}fclose(f);
}
static void mesh_confirm_checks(void)
{
 unsigned before=sends;
 calibrate_cb(NULL);assert(s.calibrate_confirm&&sends==before);
 lv_obj_t *popup=s.calibrate_confirm;calibrate_cb(NULL);assert(s.calibrate_confirm==popup);
 lv_obj_update_layout(popup);
 lv_obj_t *title=lv_obj_get_child(popup,0),*body=lv_obj_get_child(popup,1),*footer=lv_obj_get_child(popup,-1);
 inside(popup,s.popup);inside(title,popup);inside(body,popup);inside(footer,popup);
 assert(lv_obj_get_style_border_side(title,0)==LV_BORDER_SIDE_BOTTOM);
 assert(lv_obj_get_style_border_side(footer,0)==LV_BORDER_SIDE_TOP);
 assert(lv_obj_get_scrollbar_mode(body)==LV_SCROLLBAR_MODE_OFF);
 lv_area_t a,b,c;lv_obj_get_coords(title,&a);lv_obj_get_coords(body,&b);lv_obj_get_coords(footer,&c);
 assert(a.y2<b.y1&&b.y2<c.y1);
 assert(lv_obj_get_child_count(body)==2&&lv_obj_get_child_count(footer)==2);
 assert(strstr(lv_label_get_text(lv_obj_get_child(body,0)),"move the toolhead"));
 assert(strstr(lv_label_get_text(lv_obj_get_child(body,1)),"bed is clear"));
 children_inside(body);
 for(unsigned i=0;i<2;i++){lv_obj_t *button=lv_obj_get_child(footer,i);inside(button,footer);inside(lv_obj_get_child(button,0),button);assert(lv_obj_get_height(button)>=48);}
 assert(strstr(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(footer,1),0)),"Start probing"));
 mesh_confirm_capture();
 /* A compact host exercises scrolling without moving the pinned actions. */
 lv_obj_set_size(popup,440,260);lv_obj_update_layout(popup);lv_obj_get_coords(footer,&a);
 lv_obj_scroll_to_y(body,LV_COORD_MAX,LV_ANIM_OFF);lv_obj_update_layout(popup);lv_obj_get_coords(footer,&b);
 assert(!memcmp(&a,&b,sizeof(a)));inside(lv_obj_get_child(body,-1),body);
 lv_obj_send_event(lv_obj_get_child(footer,0),LV_EVENT_CLICKED,NULL);
 assert(!s.calibrate_confirm&&s.popup&&sends==before);
 state.live_data_ok=false;calibrate_cb(NULL);assert(!s.calibrate_confirm&&sends==before);
 state.live_data_ok=true;calibrate_cb(NULL);assert(s.calibrate_confirm);
  unsigned overlay_count=lv_obj_get_child_count(lv_layer_top());
  state.live_data_ok=false;confirm_calibrate_cb(NULL);assert(s.calibrate_confirm&&sends==before);
  assert(lv_obj_has_state(s.calibrate_start,LV_STATE_DISABLED));
  assert(strstr(lv_label_get_text(s.calibrate_feedback),"Waiting for Klipper"));
  assert(lv_obj_get_child_count(lv_layer_top())==overlay_count);
  state.live_data_ok=true;
  mesh_connection_refresh(NULL);
  assert(!lv_obj_has_state(s.calibrate_start,LV_STATE_DISABLED));
 footer=lv_obj_get_child(s.calibrate_confirm,-1);
 lv_obj_send_event(lv_obj_get_child(footer,1),LV_EVENT_CLICKED,NULL);
 assert(!s.calibrate_confirm&&s.popup&&sends==before+1&&!strcmp(command,"BED_MESH_CALIBRATE"));
}
static void run(void){
 valid_mesh=false;ui_bed_mesh_show(send_command);lv_obj_update_layout(s.popup);
 assert(s.canvas && lv_obj_get_width(s.popup)==(ui_theme_is_studio()?976:854) && lv_obj_get_height(s.popup)==(ui_theme_is_studio()?432:528));
 children_inside(s.popup);assert(lv_obj_get_width(s.canvas)==(ui_theme_is_studio()?976:800) && lv_obj_get_height(s.canvas)==(ui_theme_is_studio()?298:324));
 assert(!strcmp(lv_label_get_text(s.metrics),""));snapshot(ui_theme_is_studio()?"bed-mesh-layout-native":"bed-mesh-operator-native");
 valid_mesh=true;ui_bed_mesh_refresh();lv_obj_update_layout(s.popup);children_inside(s.popup);
 assert(strstr(lv_label_get_text(s.stats),"Reference mesh")&&!strchr(lv_label_get_text(s.stats),'\n'));
 assert(strstr(lv_label_get_text(s.metrics),"Min -0.200 mm")&&strstr(lv_label_get_text(s.metrics),"Range 0.400 mm"));
 lv_area_t summary,canvas,height;lv_obj_get_coords(s.stats,&summary);lv_obj_get_coords(s.canvas,&canvas);lv_obj_get_coords(s.metrics,&height);
 lv_area_t page;lv_obj_get_coords(s.popup,&page);
 if(ui_theme_is_studio())assert(page.y2<516);
 assert(summary.y2<canvas.y1&&height.y1>canvas.y2&&height.y2<page.y1+(ui_theme_is_studio()?368:456));
 assert(!strchr(lv_label_get_text(s.metrics),'\n'));
 size_t bytes=(size_t)lv_draw_buf_width_to_stride(CW,LV_COLOR_FORMAT_RGB565)*CH;
 uint8_t *opening=malloc(bytes);assert(opening);memcpy(opening,s.buf,bytes);
 plus_cb(NULL);s.view.pan_x=60;s.view.yaw+=.5f;render();
 assert(memcmp(opening,s.buf,bytes));reset_cb(NULL);
 assert(!memcmp(opening,s.buf,bytes));free(opening);
 snapshot(ui_theme_is_studio()?"bed-mesh-valid-studio":"bed-mesh-valid-operator");
  renderer_bounds();
  mesh_confirm_checks();
  assert(calibration.pending);
  calibrate_cb(NULL);assert(!s.calibrate_confirm);
  ++mesh_revision;mesh_connection_refresh(NULL);
  assert(!calibration.pending&&!calibration.expired);
 valid_mesh=false;profiles_only=true;ui_bed_mesh_refresh();
 assert(!s.mesh.valid&&s.mesh.profile_count==1&&!lv_label_get_text(s.metrics)[0]);
 const lv_image_dsc_t *cleared_image=lv_canvas_get_image(s.canvas);size_t pitch=cleared_image->header.stride/2;
 for(unsigned y=0;y<CH;y++)for(unsigned x=0;x<CW;x++)assert(s.buf[y*pitch+x]==s.buf[0]);
 profiles_only=false;ui_bed_mesh_refresh();assert(!strcmp(lv_label_get_text(s.metrics),""));
  lv_obj_delete(s.metrics);assert(!s.metrics);stats();calibrate_cb(NULL);assert(s.calibrate_confirm);
 ui_bed_mesh_close();assert(!s.popup&&!s.buf&&!s.calibrate_confirm);
}

#else
#include "ui_settings_components.c"
static void run(void){lv_obj_t *r=page_root();studio_text(r,"Settings",0,0,500,UI_FONT_TITLE,UI_TEXT);lv_obj_t *body=studio_plane(r,0,66,976,358);lv_obj_add_flag(body,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(body,LV_DIR_VER);lv_obj_t *section=ui_settings_section_create(body,"Display",0,332);ui_settings_section_add_percent_slider_row(section,"Brightness","Adjust the display backlight",69,10,100,52,clicked,NULL);ui_settings_section_add_row(section,"Theme","Choose the interface", "STUDIO Dark",120,clicked);ui_settings_section_add_row(section,"Text size","Choose the reading size","Standard",188,clicked);ui_settings_section_add_action_row(section,"Calibration","Adjust panel touch alignment","Calibrate",256,clicked,false);children_inside(section);snapshot("settings-components-native");lv_obj_delete(r);}
#endif
int main(void){lv_init();lv_display_t *d=lv_display_create(1024,600);static uint8_t buffer[1024*50*2];lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);ui_theme_set_active(UI_THEME_STUDIO_DARK);ui_theme_set_density(UI_DENSITY_COMFORTABLE);ui_theme_set_accessibility((ui_accessibility_t){0});ui_apply_root_style(lv_screen_active());state.moonraker_ok=state.live_data_ok=true;strcpy(state.printer_state,"standby");strcpy(state.homed_axes,"xyz");state.toolhead_position_valid=true;state.toolhead_x=120;state.toolhead_y=120;state.toolhead_z=1.2;for(unsigned theme=0;theme<5;theme++){
#if defined(TEST_DRYBOX) || defined(TEST_BED_MESH)
 if(theme!=UI_THEME_STUDIO_DARK && theme!=UI_THEME_OPERATOR)continue;
#else
 if(theme!=UI_THEME_STUDIO_DARK)continue;
#endif
 ui_theme_set_active(theme);
 for(unsigned density=0;density<3;density++)for(unsigned large=0;large<2;large++){ui_theme_set_density((ui_density_id_t)density);ui_theme_set_accessibility((ui_accessibility_t){.large_text=large});run();}}lv_display_delete(d);lv_deinit();puts("PASS: STUDIO native page bounds, control behavior and teardown");}
