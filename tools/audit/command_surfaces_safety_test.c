#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "custom_theme.h"
#include "moonraker.h"
#include "ui_toast.h"
#include "console_controller.h"
#include "macro_parameter_utils.h"
#include "ui_page_layout_profile.h"
const ui_page_layout_profile_t *custom_theme_page_profile(void){return NULL;}
bool custom_theme_color_override(uint32_t a,uint32_t b,uint32_t c,uint32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_metric_override(int32_t a,int32_t b,int32_t c,int32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_accent_override(uint8_t a,uint32_t *b){(void)a;(void)b;return false;}
bool custom_theme_surface_opacity(uint8_t *a){(void)a;return false;}
static moonraker_state_t live;
static uint32_t generation=1;
static unsigned sends,notes,mode,log_mode;
static bool accepted=true;
static char sent[MACRO_COMMAND_MAX],notice[192];
uint32_t moonraker_config_generation(void){return generation;}
void moonraker_state_snapshot(moonraker_state_t*out){*out=live;}
void ui_toast_show(ui_status_kind_t k,const char*t,const char*d){(void)k;assert(t&&d);notes++;snprintf(notice,sizeof(notice),"%s",d);}
static void click(lv_obj_t*o){assert(o);lv_obj_send_event(o,LV_EVENT_SHORT_CLICKED,NULL);if(lv_obj_is_valid(o))lv_obj_send_event(o,LV_EVENT_CLICKED,NULL);}
static void setup(void){generation++;accepted=true;mode=log_mode=0;live=(moonraker_state_t){.moonraker_ok=true,.live_data_ok=true};strcpy(live.printer_state,"ready");}
static void flush(lv_display_t*d,const lv_area_t*a,uint8_t*p){(void)a;(void)p;lv_display_flush_ready(d);}
#if defined(TEST_DRYBOX)
#include "macro_parameter_utils.h"
#include "ui_drybox_page.c"
#include "ui_drybox.c"
static unsigned commands;
void macro_controller_status(macro_controller_status_t *out)
{
 *out=(macro_controller_status_t){.drybox_command_mask=commands};
}
void ui_shell_raise_topbar(void){}
void ui_shell_raise_nav(void){}
static char snapshot_body[384];
void ui_dashboard_status_popup_show(const char *title,const char *body)
{
 assert(!strcmp(title,"Drybox status snapshot"));
 snprintf(snapshot_body,sizeof(snapshot_body),"%s",body);
}
static void check_status_snapshot(void)
{
 setup();
 live.capabilities.has_drybox_environment_sensor=true;
 live.capabilities.has_drybox_center_sensor=true;
 live.capabilities.has_drybox_fan=true;
 live.capabilities.has_drybox_heater=true;
 live.chamber_temp=-5;live.air_temp=-999;live.humidity=NAN;live.drybox_fan_speed=101;
 ui_drybox_show_status("192.0.2.7");
 assert(strstr(snapshot_body,"Center temp: -5.0 C") && strstr(snapshot_body,"Air temp: -- C"));
 assert(strstr(snapshot_body,"Humidity: --") && strstr(snapshot_body,"Fan: --"));
 assert(strstr(snapshot_body,"Target temp: 0.0 C") && strstr(snapshot_body,"Heater: Off"));
 assert(strstr(snapshot_body,"Klipper: Ready") && strstr(snapshot_body,"Tablet IP: 192.0.2.7"));
 const double speeds[]={0,0.4,0.499999999,0.5,100};
 const char *expected[]={"Fan: 0 %","Fan: <1 %","Fan: <1 %","Fan: 1 %","Fan: 100 %"};
 for(size_t i=0;i<sizeof(speeds)/sizeof(speeds[0]);i++){
  live.drybox_fan_speed=speeds[i];ui_drybox_show_status("--");
  assert(strstr(snapshot_body,expected[i]));
 }
 live.capabilities.has_drybox_fan=false;ui_drybox_show_status("--");
 assert(strstr(snapshot_body,"Fan: -- %"));
 live.capabilities.has_drybox_fan=true;
 live.capabilities.has_drybox_heater=false;live.heater_on=true;
 ui_drybox_show_status("--");assert(strstr(snapshot_body,"Heater: --"));
 live.live_data_ok=false;ui_drybox_show_status("--");
 assert(strstr(snapshot_body,"Fan: -- %"));
 assert(strstr(snapshot_body,"Center temp: --") && strstr(snapshot_body,"Moonraker: Connected"));
 assert(strstr(snapshot_body,"Klipper: Unavailable") && strstr(snapshot_body,"Tablet IP: --"));
 live.moonraker_ok=false;ui_drybox_show_status("--");assert(strstr(snapshot_body,"Moonraker: Offline"));
}
static void status(lv_event_t*event){(void)event;}
static bool send(const char*command){
 sends++;snprintf(sent,sizeof(sent),"%s",command);unsigned m=mode;mode=0;
 if(m==1)drybox_page_action(command,NULL);
 if(m==2)ui_drybox_hide();
 if(m==3){ui_drybox_hide();ui_drybox_show();drybox_page_action(command,NULL);}
 if(m==4){generation++;ui_drybox_hide();ui_drybox_show();drybox_page_action(command,NULL);}
 if(m==5)lv_obj_delete(s_page.panel);
 return accepted;
}
static void reset(void){ui_drybox_hide();setup();commands=(1U<<DRYBOX_COMMAND_COUNT)-1;live.capabilities.discovered=true;live.capabilities.has_drybox_macros=true;s_sent_mask=0;live.drybox_active_program=live.drybox_selected_program=UI_DRYBOX_PROGRAM_PLA;live.heater_on=true;ui_drybox_set_callbacks(send,status);ui_drybox_show();assert(s_page.panel);}
static void checks(void){
 check_status_snapshot();
 reset();
 commands=0;ui_drybox_refresh();
 for (unsigned i=1;i<DRYBOX_PROGRAM_COUNT;i++)
  assert(lv_obj_has_state(s_program_buttons[i],LV_STATE_DISABLED));
 commands=1U<<DRYBOX_STOP_COMMAND;ui_drybox_refresh();
 assert(!lv_obj_has_state(s_program_buttons[DRYBOX_PROGRAM_STOP],LV_STATE_DISABLED));
 assert(lv_obj_has_state(s_program_buttons[DRYBOX_PROGRAM_RESUME],LV_STATE_DISABLED));
 unsigned prior=sends;
 commands=0;click(s_program_buttons[DRYBOX_PROGRAM_STOP]);
 assert(sends==prior && lv_obj_has_state(s_program_buttons[DRYBOX_PROGRAM_STOP],LV_STATE_DISABLED));
 commands=1U<<DRYBOX_STOP_COMMAND;ui_drybox_refresh();click(s_program_buttons[DRYBOX_PROGRAM_STOP]);
 assert(sends==prior+1 && !strcmp(sent,"DRY_STOP"));
 reset();
 live.air_temp=31;live.chamber_temp=24;live.humidity=10;live.heater_target=60;live.drybox_fan_speed=50;
 ui_drybox_refresh();
 assert(!strcmp(lv_label_get_text(s_page.banner_label),"Monitoring"));
 assert(!strcmp(lv_label_get_text(s_page.air_label),"--.- C"));
 assert(!strcmp(lv_label_get_text(s_page.center_label),"--.- C"));
 assert(!strcmp(lv_label_get_text(s_page.humidity_label),"--.-"));
 assert(!strcmp(lv_label_get_text(s_page.heater_label),"Unavailable"));
 assert(!strcmp(lv_label_get_text(s_page.target_label),"-- C"));
 assert(!strcmp(lv_label_get_text(s_page.fan_label),"-- %"));
 live.capabilities.has_drybox_environment_sensor=true;live.humidity=0;ui_drybox_refresh();
 assert(!strcmp(lv_label_get_text(s_page.humidity_label),"0.0"));
 assert(!strcmp(lv_label_get_text(s_page.banner_label),"Ready"));
 live.capabilities.has_drybox_heater=true;ui_drybox_refresh();
 assert(!strcmp(lv_label_get_text(s_page.banner_label),"Heating"));
 reset();unsigned before=sends,nt=notes;accepted=false;click(s_program_buttons[DRYBOX_PROGRAM_PETG]);assert(sends==before+1&&s_active_program==UI_DRYBOX_PROGRAM_PLA&&notes==nt+1&&strstr(notice,"Previous program kept"));accepted=true;click(s_program_buttons[DRYBOX_PROGRAM_PETG]);assert(sends==before+2&&s_active_program==UI_DRYBOX_PROGRAM_PLA);click(s_program_buttons[DRYBOX_PROGRAM_PETG]);assert(sends==before+2);
 ui_drybox_hide();ui_drybox_show();click(s_program_buttons[DRYBOX_PROGRAM_PETG]);assert(sends==before+2);click(s_program_buttons[DRYBOX_PROGRAM_STOP]);assert(sends==before+3&&!strcmp(sent,"DRY_STOP")&&s_active_program==UI_DRYBOX_PROGRAM_PLA);live.drybox_active_program=UI_DRYBOX_PROGRAM_NONE;live.heater_on=false;ui_drybox_refresh();assert(s_active_program==UI_DRYBOX_PROGRAM_NONE);
 click(s_program_buttons[DRYBOX_PROGRAM_PETG]);assert(sends==before+3);
 click(s_program_buttons[DRYBOX_PROGRAM_PLA]);assert(sends==before+4);
 click(s_program_buttons[DRYBOX_PROGRAM_STOP]);assert(sends==before+5);
 click(s_program_buttons[DRYBOX_PROGRAM_STOP]);assert(sends==before+5);
 lv_tick_inc(5000);click(s_program_buttons[DRYBOX_PROGRAM_PETG]);assert(sends==before+6);
 for(unsigned m=1;m<=5;m++){reset();before=sends;nt=notes;mode=m;click(s_program_buttons[DRYBOX_PROGRAM_STOP]);assert(sends==before+1&&!s_drybox_dispatching);if(m==1)assert(notes==nt+1);else assert(notes==nt);if(m==2||m==5)assert(!s_page.panel&&!s_page_owner&&!s_program_buttons[1]);if(m==3){click(s_program_buttons[DRYBOX_PROGRAM_STOP]);assert(sends==before+1);}if(m==4){click(s_program_buttons[DRYBOX_PROGRAM_STOP]);assert(sends==before+2);}}
 reset();before=sends;live.live_data_ok=false;drybox_page_action("DRY_STOP",NULL);assert(sends==before);live.live_data_ok=true;generation++;drybox_page_action("DRY_STOP",NULL);assert(sends==before);ui_drybox_show();assert(s_drybox_owner==generation);click(s_program_buttons[DRYBOX_PROGRAM_STOP]);assert(sends==before+1);
 reset();lv_obj_delete(s_page.air_label);assert(!s_page.air_label);ui_drybox_refresh();lv_obj_delete(s_program_buttons[1]);assert(!s_program_buttons[1]);ui_drybox_refresh();lv_obj_delete(s_page.panel);assert(!s_page.panel&&!s_heater_dot&&!s_action_cb);ui_drybox_refresh();ui_drybox_show();assert(s_page.panel);
 ui_drybox_hide();ui_drybox_page_t old={0},next={0};assert(ui_drybox_page_create(&old,drybox_page_action,drybox_banner_text));assert(ui_drybox_page_create(&next,drybox_page_action,drybox_banner_text));lv_obj_t*button=s_program_buttons[1];lv_obj_delete(old.panel);assert(!old.panel);ui_drybox_page_cleanup(&old);assert(s_page_owner==&next&&s_program_buttons[1]==button);ui_drybox_page_cleanup(&next);assert(!s_page_owner);
}
#elif defined(TEST_MACROS)
#include "macro_controller.h"
static uint32_t catalog_generation=1;
static unsigned catalog_count=3,catalog_total=3;
static bool favorite_storage_ok=true,favorite_value,macro_present=true;
void macro_controller_status(macro_controller_status_t*out){memset(out,0,sizeof(*out));out->discovered=true;out->count=catalog_count;out->total_count=catalog_total;out->truncated=catalog_total>catalog_count;out->generation=catalog_generation;}
bool macro_controller_get(size_t i,char*out,size_t n){if(i>=3)return false;snprintf(out,n,"TEST_%u",(unsigned)i);return true;}
bool macro_controller_contains(const char *name){if(!macro_present&&!strcmp(name,"TEST_0"))return false;for(size_t i=0;i<3;i++){char candidate[64];macro_controller_get(i,candidate,sizeof(candidate));if(!strcmp(candidate,name))return true;}return false;}
bool macro_controller_is_favorite(const char*n){(void)n;return favorite_value;}
bool macro_controller_set_favorite(const char*n,bool favorite){(void)n;if(!favorite_storage_ok)return false;favorite_value=favorite;catalog_generation++;return true;}
bool macro_controller_parameters(const char*n,macro_parameter_catalog_t*out){(void)n;memset(out,0,sizeof(*out));out->count=1;strcpy(out->names[0],"VALUE");return true;}
static bool reject_macro_timer;
static lv_timer_t *macro_test_timer(lv_timer_cb_t cb,uint32_t period,void *data)
{
 return reject_macro_timer ? NULL : lv_timer_create(cb,period,data);
}
#define lv_timer_create macro_test_timer
#include "ui_macros.c"
#undef lv_timer_create
static bool macro_feedback_has(lv_obj_t *root,const char *text){
 if(lv_obj_check_type(root,&lv_label_class)&&strstr(lv_label_get_text(root),text))return true;
 for(unsigned i=0;i<lv_obj_get_child_count(root);i++)if(macro_feedback_has(lv_obj_get_child(root,i),text))return true;
 return false;
}
static bool send(const char*command){sends++;snprintf(sent,sizeof(sent),"%s",command);unsigned m=mode;mode=0;if(m==1)run_macro_cb(NULL);if(m==2)close_confirm();if(m==3){ui_macros_hide();ui_macros_show(send);}if(m==4)generation++;return accepted;}
void console_controller_add_command(const char*c){(void)c;unsigned m=log_mode;if(m!=5)log_mode=0;if(m==1)ui_macros_hide();if(m==2)generation++;if(m==3)s_command_callback=NULL;if(m==4)run_macro_cb(NULL);if(m==6)macro_present=false;}
void console_controller_add(console_entry_type_t t,const char*f,...){(void)t;(void)f;if(log_mode==5){log_mode=0;ui_macros_hide();}}
static void reset(void){macro_present=true;favorite_value=false;ui_macros_hide();setup();ui_macros_show(send);s_macros->accepted=false;click(s_macros->rows[0]);assert(s_confirm);lv_textarea_set_text(s_macros->parameter_fields[0],"42");review_macro_cb(NULL);assert(s_macros->reviewed);}
static void review(void){click(s_macros->rows[0]);lv_textarea_set_text(s_macros->parameter_fields[0],"42");review_macro_cb(NULL);}
static lv_indev_data_t favorite_pointer_data;
static void favorite_pointer_read(lv_indev_t *indev,lv_indev_data_t *data){(void)indev;*data=favorite_pointer_data;}
static void favorite_native_gesture(void){
 static lv_indev_t *pointer;
 if(!pointer){pointer=lv_indev_create();lv_indev_set_type(pointer,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(pointer,favorite_pointer_read);lv_indev_set_long_press_time(pointer,100);}
 lv_obj_scroll_to_y(s_list,0,LV_ANIM_OFF);lv_obj_update_layout(s_root);
 lv_area_t area;lv_obj_get_coords(s_macros->rows[0],&area);
 favorite_pointer_data.point=(lv_point_t){(area.x1+area.x2)/2,(area.y1+area.y2)/2};
 favorite_pointer_data.state=LV_INDEV_STATE_PRESSED;lv_indev_read(pointer);lv_tick_inc(150);lv_indev_read(pointer);
 favorite_pointer_data.state=LV_INDEV_STATE_RELEASED;lv_indev_read(pointer);
}
static void checks(void){
 reset();close_confirm();unsigned gesture_generation=catalog_generation,before_gesture=sends;
 favorite_storage_ok=true;favorite_native_gesture();assert(catalog_generation==gesture_generation+1&&!s_confirm&&sends==before_gesture);
 assert(favorite_value&&strstr(lv_label_get_text(s_macros->status),"Favorite saved"));
 favorite_native_gesture();assert(!favorite_value&&catalog_generation==gesture_generation+2&&!s_confirm&&sends==before_gesture);
 assert(strstr(lv_label_get_text(s_macros->status),"Favorite removed"));
 /* Release-generated CLICKED must remain inert even if row identities rebound. */
 lv_obj_send_event(s_macros->rows[0],LV_EVENT_CLICKED,NULL);assert(!s_confirm);
 click(s_macros->rows[0]);assert(s_confirm);close_confirm();
 lv_obj_t *row=s_macros->rows[0];
 lv_label_set_text(lv_obj_get_child(row,1),"TEST_1");
 click(row);assert(!s_confirm);
 lv_obj_delete(s_macros->rows[0]);assert(!s_macros->rows[0]);
 rebuild_macro_list();click(s_macros->rows[0]);assert(s_confirm);
 lv_obj_t *foreign=lv_button_create(s_confirm);
 lv_obj_add_event_cb(foreign,review_macro_cb,LV_EVENT_CLICKED,NULL);
 lv_obj_send_event(foreign,LV_EVENT_CLICKED,NULL);assert(!s_macros->reviewed);
 lv_obj_add_state(s_macros->review_action,LV_STATE_DISABLED);
 lv_obj_send_event(s_macros->review_action,LV_EVENT_CLICKED,NULL);assert(!s_macros->reviewed);
 close_confirm();
 reset();unsigned before_recheck=sends;log_mode=6;
 run_macro_cb(NULL);assert(sends==before_recheck&&s_confirm&&s_macros->reviewed);
 assert(macro_feedback_has(s_confirm,"no longer available"));
 macro_present=true;run_macro_cb(NULL);assert(sends==before_recheck+1&&!s_confirm);
 reset();close_confirm();unsigned before_favorites=catalog_generation;favorite_storage_ok=false;
 lv_obj_send_event(s_macros->rows[0],LV_EVENT_LONG_PRESSED,NULL);
 assert(catalog_generation==before_favorites&&strstr(lv_label_get_text(s_macros->status),"Favorite not changed"));
 favorite_storage_ok=true;lv_obj_send_event(s_macros->rows[0],LV_EVENT_LONG_PRESSED,NULL);assert(catalog_generation==before_favorites+1);
 reset();unsigned stale_before=sends;macro_present=false;
 run_macro_cb(NULL);assert(sends==stale_before&&s_confirm&&macro_feedback_has(s_confirm,"no longer available"));
 macro_run_availability();assert(lv_obj_has_state(s_macros->run_action,LV_STATE_DISABLED));
 macro_present=true;macro_run_availability();assert(!lv_obj_has_state(s_macros->run_action,LV_STATE_DISABLED));
 run_macro_cb(NULL);assert(sends==stale_before+1&&!s_confirm&&!strcmp(sent,"TEST_0 VALUE=42"));
 reset();unsigned before=sends;accepted=false;run_macro_cb(NULL);assert(sends==before+1&&s_confirm&&s_macros->reviewed&&!strcmp(s_macros->pending_command,"TEST_0 VALUE=42"));accepted=true;run_macro_cb(NULL);assert(sends==before+2&&!s_confirm&&!strcmp(sent,"TEST_0 VALUE=42"));review();run_macro_cb(NULL);assert(sends==before+2&&s_confirm);ui_macros_hide();ui_macros_show(send);review();run_macro_cb(NULL);assert(sends==before+2);lv_tick_inc(5000);run_macro_cb(NULL);assert(sends==before+3&&!s_confirm);
 for(unsigned m=1;m<=4;m++){reset();before=sends;mode=m;run_macro_cb(NULL);assert(sends==before+1&&!s_macro_dispatching);if(m==2||m==3){ui_macros_show(send);review();run_macro_cb(NULL);assert(sends==before+1);}}
 for(unsigned m=1;m<=5;m++){reset();before=sends;log_mode=m;accepted=m!=5;run_macro_cb(NULL);assert(sends==before+((m==1||m==2)?0:1)&&!s_macro_dispatching);if(m==3)assert(!s_confirm);if(m==5)assert(!s_root);}
 reset();close_confirm();click(s_macros->rows[0]);click(s_macros->parameter_fields[0]);assert(s_macros->editor);lv_obj_delete(s_macros->parameter_fields[0]);assert(!s_macros->parameter_fields[0]&&!s_macros->editor&&!s_macros->editor_target);review_macro_cb(NULL);assert(s_confirm&&!s_macros->reviewed);
 reset();close_confirm();click(s_macros->rows[0]);click(s_macros->parameter_fields[0]);lv_obj_delete(s_macros->editor_value);assert(!s_macros->editor_value);editor_done_cb(NULL);close_confirm();
 reset();before=sends;generation++;run_macro_cb(NULL);assert(sends==before);refresh_timer_cb(NULL);assert(lv_obj_has_state(s_macros->rows[0],LV_STATE_DISABLED));ui_macros_show(send);assert(s_macros->root_owner==generation&&!s_confirm);click(s_macros->rows[0]);assert(s_confirm);
 reset();ui_macros_hide();before=sends;
 reject_macro_timer=true;ui_macros_show(send);reject_macro_timer=false;
 assert(!s_refresh_timer&&strstr(lv_label_get_text(s_status),"Reopen Macros"));
 assert(lv_obj_has_state(s_macros->rows[0],LV_STATE_DISABLED));
 click(s_macros->rows[0]);lv_obj_send_event(s_macros->rows[0],LV_EVENT_LONG_PRESSED,NULL);
 run_macro_cb(NULL);assert(!s_confirm&&!favorite_value&&sends==before);
 lv_obj_t *same_root=s_root,*same_row=s_macros->rows[0];
 ui_macros_show(send);
 assert(same_root==s_root && same_row==s_macros->rows[0]);
 assert(s_refresh_timer&&!lv_obj_has_state(s_macros->rows[0],LV_STATE_DISABLED));
 click(s_macros->rows[0]);assert(s_confirm);
 close_confirm();
 strcpy(s_macros->query,"missing");macro_update_search();rebuild_macro_list();
 assert(strstr(lv_label_get_text(s_macros->empty),"No matching"));
 lv_obj_delete(s_macros->empty);assert(!s_macros->empty);
 catalog_count=0;catalog_total=1;++catalog_generation;refresh_timer_cb(NULL);
 assert(strstr(lv_label_get_text(s_macros->empty),"could not be displayed"));
 catalog_total=0;++catalog_generation;refresh_timer_cb(NULL);
 assert(strstr(lv_label_get_text(s_macros->empty),"No public macros"));
 generation++;refresh_timer_cb(NULL);click(s_macros->clear_action);
 assert(!strcmp(s_macros->query,"missing") && strstr(lv_label_get_text(s_status),"Printer changed"));
 catalog_count=catalog_total=3;ui_macros_show(send);clear_search_cb(NULL);
 reset();before=sends;live.moonraker_ok=false;run_macro_cb(NULL);assert(sends==before);ui_macros_hide();assert(!s_root&&!s_refresh_timer&&!s_command_callback&&!s_macros->editor);
}
#endif
int main(void){lv_init();lv_display_t*d=lv_display_create(1024,600);static uint8_t pixels[1024*40*2];lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);
 for(unsigned theme=0;theme<5;theme++)for(unsigned density=0;density<3;density++)for(unsigned large=0;large<2;large++){ui_theme_set_active(theme);ui_theme_set_density(density);ui_theme_set_accessibility((ui_accessibility_t){.large_text=large});checks();}
 puts("PASS: command surfaces accepted/rejected dispatch, retry, logging callback fences, duplicate guard across reopening, confirmed Drybox state, retired fields/pages and all five themes");return 0;}
