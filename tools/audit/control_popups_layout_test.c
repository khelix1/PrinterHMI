#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "custom_theme.h"
#include "ui_popup.h"
static bool reject_keyboard;
static lv_obj_t *test_keyboard(lv_obj_t *parent,lv_obj_t *input,int32_t width,int32_t height,
                               lv_align_t align,int32_t x,int32_t y,lv_keyboard_mode_t mode)
{
 return reject_keyboard ? NULL : ui_popup_add_keyboard(parent,input,width,height,align,x,y,mode);
}
#define ui_popup_add_keyboard test_keyboard
#include "ui_printer_popups.c"
#undef ui_popup_add_keyboard
#include "keyboard_layout_checks.h"
bool custom_theme_color_override(uint32_t a,uint32_t b,uint32_t c,uint32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_metric_override(int32_t a,int32_t b,int32_t c,int32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_accent_override(uint8_t a,uint32_t *b){(void)a;(void)b;return false;}
bool custom_theme_surface_opacity(uint8_t *a){(void)a;return false;}
static uint32_t generation=1;
uint32_t moonraker_config_generation(void){return generation;}
static bool linked=true,accept_send=true;
static const char *printer_state="ready";
static const char *active_hotend="extruder";
static void (*send_hook)(void);
static unsigned attempts;
static uint32_t job_revision;
void moonraker_state_snapshot(moonraker_state_t *out){memset(out,0,sizeof(*out));out->print_job_revision=job_revision;snprintf(out->active_hotend,sizeof(out->active_hotend),"%s",active_hotend);out->moonraker_ok=out->live_data_ok=linked;snprintf(out->printer_state,sizeof(out->printer_state),"%s",printer_state);}
static char sent[128];static unsigned sends;
static void send(const char *s){snprintf(sent,sizeof(sent),"%s",s);sends++;}
static bool checked_send(const char *s){attempts++;if(send_hook)send_hook();if(!accept_send)return false;send(s);return true;}
static void click(lv_obj_t *o){lv_obj_send_event(o,LV_EVENT_CLICKED,NULL);}
static uint16_t raster[1024*600];static int viewport_width=1024;
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){uint16_t *v=(uint16_t*)p;for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++)raster[y*viewport_width+x]=*v++;lv_display_flush_ready(d);}
static void snapshot(int theme,const char *name){const char *folder=getenv("CONTROL_POPUP_SCREENSHOTS");if(!folder)return;lv_refr_now(NULL);char path[512];snprintf(path,sizeof(path),"%s/%s-theme%d.ppm",folder,name,theme);FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n1024 600\n255\n");for(int i=0;i<1024*600;i++){uint16_t v=raster[i];unsigned char c[3]={(v>>11)*255/31,((v>>5)&63)*255/63,(v&31)*255/31};fwrite(c,1,3,f);}fclose(f);}
static void inside(lv_obj_t *child,lv_obj_t *parent){lv_area_t a,b;lv_obj_get_coords(child,&a);lv_obj_get_coords(parent,&b);if(!(a.x1>=b.x1&&a.x2<=b.x2&&a.y1>=b.y1&&a.y2<=b.y2)){fprintf(stderr,"Outside %d,%d..%d,%d vs %d,%d..%d,%d\n",a.x1,a.y1,a.x2,a.y2,b.x1,b.y1,b.x2,b.y2);abort();}}
static lv_obj_t *body(void){return lv_obj_get_child(s_control_popup,1);}
static lv_obj_t *presets(void){return lv_obj_get_child(body(),2);}
static void layout(void){lv_obj_update_layout(s_control_popup);lv_obj_t *footer=lv_obj_get_child(s_control_popup,-1);inside(footer,s_control_popup);for(uint32_t i=0;i<lv_obj_get_child_count(footer);i++)inside(lv_obj_get_child(footer,i),footer);
 lv_obj_t *grid=presets();lv_obj_t *cards=lv_obj_get_child(body(),0);for(uint32_t c=0;c<lv_obj_get_child_count(cards);c++){lv_obj_t *card=lv_obj_get_child(cards,c);assert(lv_obj_get_height(card)<160);for(uint32_t n=0;n<lv_obj_get_child_count(card);n++)inside(lv_obj_get_child(card,n),card);}for(uint32_t i=0;i<lv_obj_get_child_count(grid);i++){lv_obj_t *b=lv_obj_get_child(grid,i);assert(lv_obj_get_width(b)>100&&lv_obj_get_height(b)>=48);inside(b,grid);inside(lv_obj_get_child(b,0),b);lv_area_t a;lv_obj_get_coords(b,&a);for(uint32_t j=0;j<i;j++){lv_area_t c;lv_obj_get_coords(lv_obj_get_child(grid,j),&c);assert(a.x2<c.x1||c.x2<a.x1||a.y2<c.y1||c.y2<a.y1);}}
 lv_area_t before,after;lv_obj_get_coords(footer,&before);lv_obj_scroll_to_y(body(),200,LV_ANIM_OFF);lv_obj_update_layout(s_control_popup);lv_obj_get_coords(footer,&after);assert(!memcmp(&before,&after,sizeof(before)));lv_obj_scroll_to_y(body(),0,LV_ANIM_OFF);
}
static void open_custom(void){lv_obj_t *cards=lv_obj_get_child(body(),0);click(lv_obj_get_child(cards,1));assert(s_custom_temp_popup);lv_obj_update_layout(s_custom_temp_popup);lv_obj_t *footer=lv_obj_get_child(s_custom_temp_popup,-1);inside(footer,s_custom_temp_popup);for(uint32_t i=0;i<lv_obj_get_child_count(footer);i++)inside(lv_obj_get_child(footer,i),footer);assert(lv_obj_get_width(s_custom_temp_textarea)>200);keyboard_layout_check(s_custom_temp_popup,lv_obj_get_child(s_custom_temp_popup,2),s_custom_temp_textarea);}
static void delete_control(void){lv_obj_delete(s_control_popup);}
static const char *card_reading(unsigned index)
{
 lv_obj_t *cards=lv_obj_get_child(body(),0);
 return lv_label_get_text(lv_obj_get_child(lv_obj_get_child(cards,index),1));
}

static void check_control_readings(void)
{
 unsigned before=sends;
 const double invalid[]={-1,100.1,NAN,INFINITY};
 for(unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i){
  ui_printer_popups_show_part_fan(send,invalid[i]);
  assert(!strcmp(card_reading(0),"-- %"));
  for(unsigned j=0;j<5;++j)assert(!lv_obj_has_state(lv_obj_get_child(presets(),j),LV_STATE_CHECKED));
 }
 const struct { double speed; const char *text; int preset; } fan[]={
  {0,"0 %",0},{0.4,"<1 %",-1},{0.5,"1 %",-1},
  {24.49,"24 %",-1},{24.5,"25 %",1},{25.5,"26 %",-1},
  {50.2,"50 %",2},{74.9,"75 %",3},{99.5,"100 %",4}
 };
 for(unsigned i=0;i<sizeof(fan)/sizeof(fan[0]);++i){
  ui_printer_popups_show_part_fan(send,fan[i].speed);
  assert(!strcmp(card_reading(0),fan[i].text));
  for(int j=0;j<5;++j)
   assert(lv_obj_has_state(lv_obj_get_child(presets(),j),LV_STATE_CHECKED)==(j==fan[i].preset));
 }
 const struct { double target; const char *text; int preset; const char *edit; } bed[]={
  {0,"Off",5,""},{0.4,"<1 C",-1,""},{0.5,"1 C",-1,"1"},
  {59.49,"59 C",-1,"59"},{59.5,"60 C",1,"60"},{60.5,"61 C",-1,"61"},
  {NAN,"-- C",-1,""}
 };
 for(unsigned i=0;i<sizeof(bed)/sizeof(bed[0]);++i){
  ui_printer_popups_show_bed(send,59,bed[i].target);
  assert(!strcmp(card_reading(1),bed[i].text));
  for(int j=0;j<6;++j)
   assert(lv_obj_has_state(lv_obj_get_child(presets(),j),LV_STATE_CHECKED)==(j==bed[i].preset));
  open_custom();assert(!strcmp(lv_textarea_get_text(s_custom_temp_textarea),bed[i].edit));
 }
 ui_printer_popups_show_bed(send,60.5,60.5);
 assert(!strcmp(card_reading(0),"61 C") && !strcmp(card_reading(1),"61 C"));
 ui_printer_popups_show_nozzle(send,200.5,200.5);
 assert(!strcmp(card_reading(0),"201 C") && !strcmp(card_reading(1),"201 C"));
 ui_printer_popups_show_bed(send,0.4,0.4);
 assert(!strcmp(card_reading(0),"<1 C") && !strcmp(card_reading(1),"<1 C"));
 ui_printer_popups_show_nozzle(send,0,0);
 assert(!strcmp(card_reading(0),"0 C") && !strcmp(card_reading(1),"Off"));
 linked=false;ui_printer_popups_show_bed(send,60,60);
 assert(!strcmp(card_reading(0),"-- C") && !strcmp(card_reading(1),"-- C"));
 open_custom();assert(!lv_textarea_get_text(s_custom_temp_textarea)[0]);linked=true;
 ui_printer_popups_show_nozzle(send,INFINITY,320);
 assert(!strcmp(card_reading(0),"-- C") && !strcmp(card_reading(1),"320 C"));
 open_custom();assert(!lv_textarea_get_text(s_custom_temp_textarea)[0]);
 set_custom_temp_cb(NULL);assert(sends==before && s_custom_temp_popup);
 ui_printer_popups_show_nozzle(send,-5,300);open_custom();
 assert(!strcmp(card_reading(0),"-5 C") && !strcmp(lv_textarea_get_text(s_custom_temp_textarea),"300"));
 lv_obj_delete(s_control_popup);
}
static void check_keyboard_retry(void)
{
 unsigned before=sends;
 ui_printer_popups_show_bed(send,59,60);
 lv_obj_t *target=lv_obj_get_child(lv_obj_get_child(body(),0),1);
 reject_keyboard=true;click(target);reject_keyboard=false;
 assert(s_custom_temp_popup && !s_custom_temp_textarea);
 assert(strstr(lv_label_get_text(s_custom_temp_status),"Keyboard unavailable"));
 lv_obj_t *footer=lv_obj_get_child(s_custom_temp_popup,-1);
 assert(lv_obj_get_child_count(footer)==1);
 set_custom_temp_cb(NULL);
 click(lv_obj_get_child(footer,0));
 assert(sends==before && !s_custom_temp_popup && s_control_popup);
 open_custom();assert(!strcmp(lv_textarea_get_text(s_custom_temp_textarea),"60"));
 lv_textarea_set_text(s_custom_temp_textarea,"65");
 click(lv_obj_get_child(lv_obj_get_child(s_custom_temp_popup,-1),1));
 assert(sends==before+1 && !strcmp(sent,"M140 S65") && !s_control_popup);
}
static void delete_editor(void){lv_obj_delete(s_custom_temp_popup);}
static void delete_status(void){lv_obj_delete(s_custom_temp_status);}
static void change_printer(void){generation++;}
static void reenter_control(void){
 if(s_custom_temp_popup)set_custom_temp_cb(NULL);
 else click(lv_obj_get_child(presets(),0));
 ui_printer_popups_show_nozzle(send,200,215);
}
static void lifetime_checks(void){
 for(int theme=0;theme<5;theme++){
  ui_theme_set_active(theme);unsigned top=lv_obj_get_child_count(lv_layer_top());
  for(int repeat=0;repeat<10;repeat++){
   ui_printer_popups_show_bed(send,60,60);open_custom();
   lv_textarea_set_text(s_custom_temp_textarea,"83");
   open_custom();assert(!strcmp(lv_textarea_get_text(s_custom_temp_textarea),"83"));
   lv_obj_delete(s_control_popup);assert(!s_control_popup&&!s_custom_temp_popup&&!s_custom_temp_status&&!s_custom_temp_textarea);
   set_custom_temp_cb(NULL);assert(lv_obj_get_child_count(lv_layer_top())==top);
  }
  for(int custom=0;custom<2;custom++)for(int hook=0;hook<5;hook++)for(int accepted=0;accepted<2;accepted++){
   ui_printer_popups_show_bed(send,60,60);
   if(custom){open_custom();lv_textarea_set_text(s_custom_temp_textarea,"83");}
   unsigned before=attempts;accept_send=accepted;
   send_hook=(void(*[])(void)){delete_control,custom?delete_editor:delete_control,change_printer,reenter_control,custom?delete_status:delete_control}[hook];
   if(custom)set_custom_temp_cb(NULL);else click(lv_obj_get_child(presets(),1));
   send_hook=NULL;assert(attempts==before+1&&!s_control_dispatching);
   if(hook==3){
    if(accepted)assert(!s_control_popup);
    else {assert(s_control_popup);if(custom)assert(!strcmp(lv_textarea_get_text(s_custom_temp_textarea),"83"));}
   }
   if(s_control_popup)lv_obj_delete(s_control_popup);
   assert(!s_custom_temp_popup&&lv_obj_get_child_count(lv_layer_top())==top);
  }
  accept_send=true;
  for(int legacy=0;legacy<2;legacy++){
   ui_printer_popups_set_control_sender(legacy?NULL:checked_send);
   ui_printer_popups_show_bed(send,60,60);open_custom();lv_textarea_set_text(s_custom_temp_textarea,"83");
   strcpy(sent,"unchanged");unsigned before=sends;printer_state="shutdown";set_custom_temp_cb(NULL);
   assert(sends==before&&s_custom_temp_popup&&!strcmp(lv_textarea_get_text(s_custom_temp_textarea),"83"));
   printer_state="printing";set_custom_temp_cb(NULL);assert(sends==before+1&&!strcmp(sent,"M140 S83")&&!s_control_popup);
  }
  ui_printer_popups_set_control_sender(checked_send);printer_state="ready";
 }
}
int main(void){lv_init();lv_display_t *d=lv_display_create(1024,600);static uint8_t buffer[1024*40*2];lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);
 for(int width_case=0;width_case<3;width_case++)for(int theme=0;theme<5;theme++)for(int density=0;density<3;density++)for(int large=0;large<2;large++){
  viewport_width=(int[]){1024,640,480}[width_case];lv_display_set_resolution(d,viewport_width,width_case==2?400:600);ui_theme_set_active(theme);ui_theme_set_density(density);ui_theme_set_accessibility((ui_accessibility_t){.large_text=large});
  ui_printer_popups_show_nozzle(send,204,215);layout();if(!width_case&&density==1&&large)snapshot(theme,"nozzle");unsigned before=sends;click(lv_obj_get_child(presets(),1));assert(sends==before+1&&!strcmp(sent,"M104 S200")&&!s_control_popup);
  ui_printer_popups_show_bed(send,59,60);layout();open_custom();if(!width_case&&density==1&&large)snapshot(theme,"keyboard");lv_textarea_set_text(s_custom_temp_textarea,"999");set_custom_temp_cb(NULL);assert(s_custom_temp_popup&&sends==before+1);lv_textarea_set_text(s_custom_temp_textarea,"0");set_custom_temp_cb(NULL);assert(!s_custom_temp_popup&&!s_control_popup&&!strcmp(sent,"M140 S0"));
  ui_printer_popups_show_part_fan(send,50);layout();click(lv_obj_get_child(presets(),3));assert(!s_control_popup&&!strcmp(sent,"M106 S191"));
  ui_printer_popups_show_nozzle(send,-200,-1);layout();open_custom();lv_obj_t *footer=lv_obj_get_child(s_custom_temp_popup,-1);click(lv_obj_get_child(footer,0));assert(!s_custom_temp_popup&&s_control_popup);click(lv_obj_get_child(lv_obj_get_child(s_control_popup,-1),0));assert(!s_control_popup);
 }
 check_control_readings();
 check_keyboard_retry();
 // Dynamic hotend prefixes still address the selected heater, not M104's default.
 lv_display_set_resolution(d,1024,600);viewport_width=1024;s_send_gcode_cb=send;const char *cmds[]={"SET_HEATER_TEMPERATURE HEATER=extruder1 TARGET=215","SET_HEATER_TEMPERATURE HEATER=extruder1 TARGET=0"};const char *labels[]={"215 C","OFF"};double values[]={215,0};show_control_popup("T1 TEMPERATURE",210,215,"C",true,cmds,labels,values,2,"CUSTOM T1 TEMP","SET_HEATER_TEMPERATURE HEATER=extruder1 TARGET=",300);layout();open_custom();lv_textarea_set_text(s_custom_temp_textarea,"230");lv_obj_t *keyboard=lv_obj_get_child(s_custom_temp_popup,2);lv_obj_send_event(keyboard,LV_EVENT_READY,NULL);assert(!strcmp(sent,"SET_HEATER_TEMPERATURE HEATER=extruder1 TARGET=230")&&!s_control_popup&&!s_custom_temp_popup);
 ui_printer_popups_set_control_sender(checked_send);ui_printer_popups_show_bed(send,60,60);open_custom();
 lv_textarea_set_text(s_custom_temp_textarea,"80");unsigned before=sends;accept_send=false;
 keyboard=lv_obj_get_child(s_custom_temp_popup,2);lv_obj_send_event(keyboard,LV_EVENT_READY,NULL);
 assert(s_custom_temp_popup&&sends==before&&!strcmp(lv_textarea_get_text(s_custom_temp_textarea),"80")&&strstr(lv_label_get_text(s_custom_temp_status),"Send failed"));
 accept_send=true;linked=false;lv_obj_send_event(keyboard,LV_EVENT_READY,NULL);assert(sends==before&&s_custom_temp_popup);
 linked=true;job_revision++;lv_obj_send_event(keyboard,LV_EVENT_READY,NULL);
 assert(sends==before&&strstr(lv_label_get_text(s_custom_temp_status),"Print changed"));
 linked=true;generation++;lv_obj_send_event(keyboard,LV_EVENT_READY,NULL);assert(sends==before&&strstr(lv_label_get_text(s_custom_temp_status),"Printer changed"));
 lv_obj_send_event(keyboard,LV_EVENT_CANCEL,NULL);assert(!s_custom_temp_popup&&s_control_popup);lv_obj_delete(s_control_popup);
 ui_printer_popups_show_bed(send,60,60);open_custom();lv_textarea_set_text(s_custom_temp_textarea,"80");keyboard=lv_obj_get_child(s_custom_temp_popup,2);lv_obj_send_event(keyboard,LV_EVENT_READY,NULL);assert(sends==before+1&&!s_custom_temp_popup&&!s_control_popup);
 ui_printer_popups_show_bed(send,60,60);open_custom();lv_obj_delete(s_control_popup);assert(!s_custom_temp_popup&&!s_custom_temp_textarea);
 ui_printer_popups_show_part_fan(send,50);accept_send=false;click(lv_obj_get_child(presets(),3));assert(s_control_popup&&sends==before+1);accept_send=true;click(lv_obj_get_child(presets(),3));assert(!s_control_popup&&sends==before+2);
 /* Generic nozzle controls must retain their active-hotend identity. */
 ui_printer_popups_show_nozzle(send,205,210);before=sends;active_hotend="extruder1";
 click(lv_obj_get_child(presets(),1));assert(s_control_popup&&sends==before);
 open_custom();lv_textarea_set_text(s_custom_temp_textarea,"225");set_custom_temp_cb(NULL);
 assert(sends==before&&s_custom_temp_popup&&strstr(lv_label_get_text(s_custom_temp_status),"Active hotend changed"));
 close_custom_temp_cb(NULL);lv_obj_delete(s_control_popup);
 ui_printer_popups_show_nozzle(send,205,210);click(lv_obj_get_child(presets(),1));assert(!s_control_popup&&sends==before+1&&!strcmp(sent,"M104 S200"));
 /* A selected heater's explicit command remains bound to it across tool changes. */
 show_control_popup("T1",205,210,"C",true,cmds,labels,values,2,"T1","SET_HEATER_TEMPERATURE HEATER=extruder1 TARGET=",300);
 active_hotend="extruder";open_custom();lv_textarea_set_text(s_custom_temp_textarea,"225");set_custom_temp_cb(NULL);
 assert(sends==before+2&&!strcmp(sent,"SET_HEATER_TEMPERATURE HEATER=extruder1 TARGET=225"));
 ui_printer_popups_show_part_fan(send,50);lv_obj_t *preset=lv_obj_get_child(presets(),3);before=sends;
 lv_obj_add_state(preset,LV_STATE_DISABLED);click(preset);assert(s_control_popup&&sends==before);lv_obj_remove_state(preset,LV_STATE_DISABLED);
 lv_obj_t *foreign=lv_button_create(lv_screen_active());lv_obj_add_event_cb(foreign,gcode_button_event_cb,LV_EVENT_CLICKED,"M106 S255");click(foreign);assert(sends==before&&s_control_popup);lv_obj_delete(foreign);
 lv_obj_t *label=lv_obj_get_child(preset,0);lv_obj_add_flag(label,LV_OBJ_FLAG_EVENT_BUBBLE);click(label);assert(sends==before&&s_control_popup);
 click(preset);assert(!s_control_popup&&sends==before+1&&!strcmp(sent,"M106 S191"));
 lifetime_checks();
 puts("PASS: callback deletion/printer change/reentry, retry input, shutdown and active-print controls; native popup wrapping/scroll, pinned actions, five themes/densities/text sizes, 1024/640/480 widths, preset/custom/zero/range/keyboard commands and teardown");return 0;}
