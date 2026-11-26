#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "custom_theme.h"
#include "ui_dashboard_page.h"
#include "ui_shell.h"
#include "ui_global_estop.h"
#include "ui_theme_studio.h"
/* Inspect actual component handles; service/transport calls are stubbed below. */
#include "ui_status_banner.c"
#include "ui_active_print.c"
#include "ui_machine_status.c"
#include "ui_command_bar.c"
bool custom_theme_color_override(uint32_t a,uint32_t b,uint32_t c,uint32_t*d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_metric_override(int32_t a,int32_t b,int32_t c,int32_t*d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_accent_override(uint8_t a,uint32_t*b){(void)a;(void)b;return false;}
bool custom_theme_surface_opacity(uint8_t*a){(void)a;return false;}
const ui_dashboard_layout_profile_t *custom_theme_dashboard_profile(void){return NULL;}
const ui_page_layout_profile_t *custom_theme_page_profile(void){return NULL;}
static char last_action[32];static int lightboxes,selected_page;
void ui_command_bar_action(const char *s){snprintf(last_action,sizeof(last_action),"%s",s);}
void ui_shell_page_action(ui_shell_page_t page){selected_page=page;}
void ui_preview_lightbox_show_file_object(lv_obj_t *o,const char *f){(void)o;(void)f;lightboxes++;}
static bool send_ok=true;static unsigned stop_calls,toasts;
static uint32_t recovery_owner=1;
uint32_t moonraker_config_generation(void){return recovery_owner;}
void ui_toast_show(ui_status_kind_t k,const char*t,const char*d){(void)k;(void)t;(void)d;toasts++;}
static bool sent(const char *gcode){snprintf(last_action,sizeof(last_action),"%s",gcode);stop_calls++;return send_ok;}
moonraker_filament_status_t moonraker_filament_state_status(const moonraker_filament_state_t*s,size_t*p,size_t*e){(void)s;*p=1;*e=1;return MOONRAKER_FILAMENT_READY;}
static lv_point_t touch_point;
static bool pressed;
static void read_pointer(lv_indev_t *i,lv_indev_data_t *d){(void)i;d->point=touch_point;d->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static void tap(lv_indev_t *i,int x,int y){touch_point=(lv_point_t){x,y};pressed=true;lv_indev_read(i);pressed=false;lv_indev_read(i);}
static unsigned invalidations;
static void invalidated(lv_event_t *e){(void)e;++invalidations;}
static void steady_dashboard(lv_display_t *display,const ui_dashboard_page_t *page)
{
    lv_refr_now(display);
    invalidations=0;
    for(unsigned i=0;i<12;i++){
        ui_active_print_set(page->active_print_host,"171 / 267","01:06","REM 00:38");
        ui_machine_status_set(page->machine_status_host,"210.0/210.0°","60.0/60.0°","45.0 C","18.0 %RH","125 mm/s","8.3 mm3/s","65%");
        ui_machine_status_set_connection(page->machine_status_host,true);
        ui_machine_status_set_filament(page->machine_status_host,true,NULL);
    }
    assert(!invalidations);
}
static uint16_t raster[1024*600];
static void flush(lv_display_t*d,const lv_area_t*a,uint8_t*p){uint16_t*v=(uint16_t*)p;for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++)raster[y*1024+x]=*v++;lv_display_flush_ready(d);}
static void screenshot(const char*name){const char*folder=getenv("STUDIO_SCREENSHOTS");if(!folder)return;lv_refr_now(NULL);char path[512];snprintf(path,sizeof(path),"%s/%s.ppm",folder,name);FILE*f=fopen(path,"wb");assert(f);fprintf(f,"P6\n1024 600\n255\n");for(int i=0;i<1024*600;i++){uint16_t v=raster[i];unsigned char c[3]={(v>>11)*255/31,((v>>5)&63)*255/63,(v&31)*255/31};fwrite(c,1,3,f);}fclose(f);}
static void inside(lv_obj_t*c,lv_obj_t*p){lv_area_t a,b;lv_obj_get_coords(c,&a);lv_obj_get_coords(p,&b);if(a.x1<b.x1||a.x2>b.x2||a.y1<b.y1||a.y2>b.y2){fprintf(stderr,"Outside: %s (%d %d %d %d) vs (%d %d %d %d)\n",lv_obj_check_type(c,&lv_label_class)?lv_label_get_text(c):"object",a.x1,a.y1,a.x2,a.y2,b.x1,b.y1,b.x2,b.y2);abort();}}
static void labels(lv_obj_t*o){for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t*c=lv_obj_get_child(o,i);if(lv_obj_has_flag(c,LV_OBJ_FLAG_HIDDEN))continue;inside(c,o);if(lv_obj_check_type(c,&lv_label_class)){const lv_font_t*f=lv_obj_get_style_text_font(c,0);if(!strchr(lv_label_get_text(c),'\n')) assert(lv_obj_get_height(c)<=f->line_height+lv_obj_get_style_pad_top(c,0)+lv_obj_get_style_pad_bottom(c,0));}else labels(c);}}
static lv_obj_t *find(lv_obj_t*o,const char*t){if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),t))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t*c=find(lv_obj_get_child(o,i),t);if(c)return c;}return NULL;}
static void click(lv_obj_t*o){lv_obj_send_event(o,LV_EVENT_CLICKED,NULL);}
static void check_hotends(lv_obj_t *panel)
{
 machine_status_ctx_t *ctx=lv_obj_get_user_data(panel);
 moonraker_hotend_t tools[]={{"extruder",205,210,false},{"extruder1",220,225,true},
    {"extruder2",240,245,false},{"extruder3",27,0,false}};
 ui_machine_status_set_hotends(panel,tools,2,true);
 assert(!strcmp(lv_label_get_text(ctx->hotend_readings[0]),"T0 205.0/210.0°"));
 assert(!strcmp(lv_label_get_text(ctx->hotend_readings[1]),"T1 220.0/225.0°"));
 assert(lv_obj_has_flag(ctx->hotend_readings[2],LV_OBJ_FLAG_HIDDEN));
 assert(lv_color_eq(lv_obj_get_style_text_color(ctx->hotend_readings[1],0),UI_OK_BRIGHT));
 const lv_font_t *two_font=lv_obj_get_style_text_font(ctx->hotend_readings[0],0);
 int two_height=two_font->line_height;
 if(ctx->studio) {
  assert(lv_obj_get_style_text_font(ctx->bed_setpoint,0)==two_font);
  assert(lv_obj_get_style_text_font(ctx->nozzle_setpoint,0)==two_font);
  assert(lv_color_eq(lv_obj_get_style_text_color(ctx->bed_setpoint,0),
                    lv_obj_get_style_text_color(ctx->hotend_readings[0],0)));
 }
 ui_machine_status_set_hotends(panel,tools,3,true);
 assert(lv_obj_has_flag(ctx->hotend_readings[3],LV_OBJ_FLAG_HIDDEN));
 ui_machine_status_set_hotends(panel,tools,4,true);
 if (ctx->studio) {
  ui_studio_set_temperature(ctx->bed,ctx->bed_setpoint,"59.9/60.0°");
  assert(lv_obj_get_style_text_font(ctx->bed,0)==ui_font_with_fallback(&ui_studio_font_48));
  assert(!strcmp(lv_label_get_text(ctx->bed_setpoint),"/60.0°"));
 }
 int four_height=lv_obj_get_style_text_font(ctx->hotend_readings[0],0)->line_height;
 assert(two_height>=four_height);
 if (ctx->studio) assert(two_height>four_height);
 lv_obj_update_layout(panel);
 labels(panel);
 lv_area_t bed;lv_obj_get_coords(ctx->bed,&bed);
 for(size_t i=0;i<4;i++){
  lv_obj_t *row=ctx->hotend_readings[i];lv_point_t size;lv_area_t a;
  assert(!lv_obj_has_flag(row,LV_OBJ_FLAG_HIDDEN));
  const lv_font_t *f=lv_obj_get_style_text_font(row,0);
  lv_text_get_size(&size,lv_label_get_text(row),f,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
  assert(size.x<=lv_obj_get_width(row)&&size.y<=lv_obj_get_height(row));
  lv_obj_get_coords(row,&a);assert(a.y2<bed.y1);
 }
 ui_machine_status_set_hotends(panel,tools,4,false);
 assert(!strcmp(lv_label_get_text(ctx->hotend_readings[1]),"T1 --/--°"));
 ui_machine_status_set_hotends(panel,tools+2,2,true);
 assert(!strcmp(lv_label_get_text(ctx->hotend_readings[0]),"T2 240.0/245.0°"));
 ui_machine_status_set_hotends(panel,tools,1,true);
 assert(!lv_obj_has_flag(ctx->nozzle,LV_OBJ_FLAG_HIDDEN));
 assert(lv_obj_has_flag(ctx->hotend_readings[0],LV_OBJ_FLAG_HIDDEN));
}

int main(void){
 lv_init();lv_display_t*d=lv_display_create(1024,600);static uint8_t buffer[1024*60*2];lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);lv_display_add_event_cb(d,invalidated,LV_EVENT_INVALIDATE_AREA,NULL);
 lv_indev_t *pointer=lv_indev_create();lv_indev_set_type(pointer,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(pointer,read_pointer);
 assert(ui_global_estop_init(sent));
 for(unsigned large=0;large<2;large++) for(unsigned density=0;density<3;density++){
  ui_theme_set_active(UI_THEME_STUDIO_DARK);ui_theme_set_density(density);ui_theme_set_accessibility((ui_accessibility_t){.large_text=large});ui_apply_root_style(lv_screen_active());

  ui_shell_create();ui_shell_set_active_printer_name("Sermoon D1");ui_shell_create_nav();

  ui_dashboard_page_t page=ui_dashboard_page_create(lv_screen_active());

  ui_status_banner_set(page.banner_host,"PRINTING","Spool holder.gcode","ETA 3:42 PM","64%");
  ui_active_print_set(page.active_print_host,"171 / 267","01:06","REM 00:38");

  ui_machine_status_set(page.machine_status_host,"210.0/210.0°","60.0/60.0°","45.0 C","18.0 %RH","125 mm/s","8.3 mm3/s","65%");
  ui_machine_status_set_connection(page.machine_status_host,true);ui_machine_status_set_filament(page.machine_status_host,true,NULL);

  steady_dashboard(d,&page);
  ui_command_bar_update("printing",true);lv_obj_update_layout(lv_screen_active());
  assert(lv_obj_get_width(page.root)==976&&lv_obj_get_height(page.root)==424);labels(page.root);
  machine_status_ctx_t *thermal=lv_obj_get_user_data(page.machine_status_host);
  assert(!strcmp(lv_label_get_text(thermal->nozzle),"210.0"));
  assert(!strcmp(lv_label_get_text(thermal->nozzle_setpoint),"/210.0°"));
  assert(!strcmp(lv_label_get_text(thermal->bed),"60.0"));
  assert(!strcmp(lv_label_get_text(thermal->bed_setpoint),"/60.0°"));
  assert(lv_obj_get_style_text_font(thermal->nozzle,0)==ui_font_with_fallback(&ui_studio_font_48));
  assert(lv_obj_get_style_text_font(thermal->nozzle,0)==lv_obj_get_style_text_font(thermal->bed,0));
  const char *decimal_pairs[]={"99.9/210.0°","100.0/210.0°","199.9/210.0°","200.0/210.0°","208.8/210.0°"};
  for(size_t i=0;i<sizeof(decimal_pairs)/sizeof(decimal_pairs[0]);i++) {
    ui_machine_status_set(page.machine_status_host,decimal_pairs[i],"60.0/60.0°",NULL,NULL,NULL,NULL,NULL);
    assert(lv_obj_get_style_text_font(thermal->nozzle,0)==ui_font_with_fallback(&ui_studio_font_48));
  }
  ui_machine_status_set(page.machine_status_host,"210.0/210.0°","120.0/120.0°",NULL,NULL,NULL,NULL,NULL);
  lv_obj_update_layout(page.machine_status_host);
  lv_point_t reading;
  lv_text_get_size(&reading,lv_label_get_text(thermal->bed),
      lv_obj_get_style_text_font(thermal->bed,0),0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
  assert(reading.x<=lv_obj_get_width(thermal->bed));
  ui_machine_status_set(page.machine_status_host,"888.8/888.8°","888.8/888.8°",NULL,NULL,NULL,NULL,NULL);
  lv_obj_update_layout(page.machine_status_host);
  labels(page.machine_status_host);
  lv_text_get_size(&reading,lv_label_get_text(thermal->bed_setpoint),
      lv_obj_get_style_text_font(thermal->bed_setpoint,0),0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
  assert(reading.x<=lv_obj_get_width(thermal->bed_setpoint));
  ui_machine_status_set(page.machine_status_host,"210.0/210.0°","60.0/60.0°",NULL,NULL,NULL,NULL,NULL);
  check_hotends(page.machine_status_host);
  /* Three action routes retain their application contracts; paused swaps resume. */
  click(s_pause_button);assert(!strcmp(last_action,"PAUSE"));click(s_cancel_button);assert(!strcmp(last_action,"CANCEL_PRINT"));click(s_object_button);assert(!strcmp(last_action,"CANCEL_OBJECT"));
  ui_command_bar_update("paused",true);assert(lv_obj_has_flag(s_pause_button,LV_OBJ_FLAG_HIDDEN));assert(!lv_obj_has_flag(s_resume_button,LV_OBJ_FLAG_HIDDEN));click(s_resume_button);assert(!strcmp(last_action,"RESUME"));ui_command_bar_update("printing",true);
  for(int i=0;i<8;i++){const char*names[]={"Dashboard","Printer","Files","Camera","Tools","Console","Drybox","Settings"};lv_obj_t*l=find(lv_screen_active(),names[i]);assert(l);assert(lv_obj_get_height(l)<=lv_obj_get_style_text_font(l,0)->line_height);click(lv_obj_get_parent(l));assert(selected_page==i);}ui_shell_set_active_nav(0);
  lv_obj_t*estop=find(lv_screen_active(),LV_SYMBOL_WARNING " E-STOP");assert(estop);labels(lv_obj_get_parent(lv_obj_get_parent(estop)));

  /* Hit-test through the transparent status overlay into the real preview. */
  static uint16_t tiny[4];s_active_print_thumb_canvas_buf=tiny;
  ui_active_print_thumb_show_canvas_from_buffer(page.active_print_host,2,2,"fixture.gcode");
  int before=lightboxes;tap(pointer,160,300);assert(lightboxes==before+1);
  ui_active_print_thumb_delete_canvas();ui_active_print_thumb_set_placeholder(page.active_print_host,"Model preview\n\nNo preview loaded");
  if(density==1)screenshot(large?"studio-dark-large":"studio-dark");

  lv_area_t stop_area;lv_obj_get_coords(lv_obj_get_parent(estop),&stop_area);
  unsigned stop_before=stop_calls,toast_before=toasts;send_ok=false;
  tap(pointer,(stop_area.x1+stop_area.x2)/2,(stop_area.y1+stop_area.y2)/2);
  assert(stop_calls==stop_before+1&&!strcmp(last_action,"M112")&&toasts==toast_before&&find(lv_layer_top(),"Stop not confirmed"));
  send_ok=true;tap(pointer,(stop_area.x1+stop_area.x2)/2,(stop_area.y1+stop_area.y2)/2);
  assert(stop_calls==stop_before+2&&!strcmp(last_action,"M112"));
  lv_obj_t *close=find(lv_layer_top(),LV_SYMBOL_CLOSE " Close");assert(close);click(lv_obj_get_parent(close));
  /* Unknown/capability-less values remain explicit, never fake zero. */
  ui_machine_status_set(page.machine_status_host,"--/--°","N/A","N/A","N/A","-- mm/s","-- mm3/s","N/A");machine_status_ctx_t*m=lv_obj_get_user_data(page.machine_status_host);assert(!strcmp(lv_label_get_text(m->nozzle),"--"));assert(!strcmp(lv_label_get_text(m->bed),"N/A"));
  ui_command_bar_update("standby",false);assert(lv_obj_has_state(s_pause_button,LV_STATE_DISABLED)&&lv_obj_has_state(s_cancel_button,LV_STATE_DISABLED));
  /* Overlay/root styles must not resize small nested empty-state widgets. */
  lv_obj_t*nested=lv_obj_create(page.root);lv_obj_set_size(nested,400,200);ui_apply_root_style(nested);assert(lv_obj_get_style_width(nested,0)==400);lv_obj_delete(nested);

  ui_dashboard_page_destroy(&page);ui_shell_destroy();assert(!find(lv_screen_active(),LV_SYMBOL_WARNING " E-STOP"));
 }
 /* Native Operator Dashboard, with its own cards and typography retained. */
 for(unsigned large=0;large<2;large++)for(unsigned density=0;density<3;density++){
  ui_theme_set_active(UI_THEME_OPERATOR);ui_theme_set_density(density);ui_theme_set_accessibility((ui_accessibility_t){.large_text=large});ui_apply_root_style(lv_screen_active());
  ui_shell_create();ui_shell_create_nav();ui_shell_set_active_printer_name("Sermoon D1");
  ui_dashboard_page_t page=ui_dashboard_page_create(lv_screen_active());
  ui_status_banner_set(page.banner_host,"PRINTING","Spool holder.gcode","ETA 3:42 PM","64%");
  ui_active_print_set(page.active_print_host,"171 / 267","01:06","REM 00:38");
  ui_machine_status_set(page.machine_status_host,"210.0/210.0°","60.0/60.0°","45 C","18 %RH","125 mm/s","8.3 mm3/s","65%");
  ui_machine_status_set_connection(page.machine_status_host,true);ui_machine_status_set_filament(page.machine_status_host,true,NULL);
  ui_command_bar_update("printing",true);lv_obj_update_layout(lv_screen_active());labels(page.root);
  check_hotends(page.machine_status_host);
  active_print_ctx_t *active=lv_obj_get_user_data(page.active_print_host);
  lv_area_t preview,timing;lv_obj_get_coords(active->preview_box,&preview);lv_obj_get_coords(active->footer,&timing);assert(preview.y2<timing.y1);
  const lv_font_t *font=lv_obj_get_style_text_font(active->footer,0);lv_point_t measured;
  lv_text_get_size(&measured,lv_label_get_text(active->footer),font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);assert(measured.x<=lv_obj_get_width(active->footer));
  assert(find(page.root,"Active print")&&find(page.root,"Machine status")&&find(page.root,"Air temp"));
  click(s_pause_button);assert(!strcmp(last_action,"PAUSE"));click(s_object_button);assert(!strcmp(last_action,"CANCEL_OBJECT"));click(s_cancel_button);assert(!strcmp(last_action,"CANCEL_PRINT"));
  ui_command_bar_update("paused",true);assert(lv_obj_has_flag(s_pause_button,LV_OBJ_FLAG_HIDDEN));click(s_resume_button);assert(!strcmp(last_action,"RESUME"));
  if(density==1)screenshot(large?"dashboard-operator-large":"dashboard-operator");
  ui_dashboard_page_destroy(&page);ui_shell_destroy();
 }
 /* Page roots are fixed; only explicit Files/Settings content may scroll. */
 ui_theme_set_active(UI_THEME_STUDIO_DARK);lv_obj_t*aux=lv_obj_create(lv_screen_active());lv_obj_set_size(aux,854,528);ui_apply_surface_role(aux,UI_SURFACE_PAGE_DEEP);lv_obj_update_layout(aux);assert(lv_obj_get_height(aux)==424);assert(!lv_obj_has_flag(aux,LV_OBJ_FLAG_SCROLLABLE));lv_obj_delete(aux);

 for(unsigned theme=UI_THEME_CLASSIC;theme<=UI_THEME_STUDIO_DARK;theme++){
  recovery_owner++;ui_theme_set_active(theme);
  ui_dashboard_page_t hotend_page=ui_dashboard_page_create(lv_screen_active());
  check_hotends(hotend_page.machine_status_host);ui_dashboard_page_destroy(&hotend_page);
  ui_shell_create();ui_shell_create_nav();ui_shell_set_active_printer_name("Sermoon D1");lv_obj_update_layout(lv_screen_active());
  lv_obj_t *button_label=find(lv_screen_active(),LV_SYMBOL_WARNING " E-STOP");assert(button_label);lv_area_t a;lv_obj_get_coords(lv_obj_get_parent(button_label),&a);
  unsigned before=stop_calls;tap(pointer,(a.x1+a.x2)/2,(a.y1+a.y2)/2);assert(stop_calls==before+1&&!strcmp(last_action,"M112"));
  assert(find(lv_layer_top(),"Stop request sent"));lv_obj_t *restart=find(lv_layer_top(),LV_SYMBOL_REFRESH " Restart Klipper");assert(restart);
  send_ok=false;unsigned old_toasts=toasts;click(lv_obj_get_parent(restart));assert(toasts==old_toasts&&find(lv_layer_top(),"Restart not sent. Check the printer connection and try again."));
  send_ok=true;click(lv_obj_get_parent(restart));assert(!strcmp(last_action,"FIRMWARE_RESTART")&&find(lv_layer_top(),"Restart requested. Wait for the printer to reconnect before continuing."));lv_obj_t *close=find(lv_layer_top(),LV_SYMBOL_CLOSE " Close");assert(close);click(lv_obj_get_parent(close));ui_shell_destroy();
 }
 for(unsigned theme=0;theme<5;theme++)for(unsigned density=0;density<3;density++)for(unsigned large=0;large<2;large++)for(unsigned size=0;size<3;size++) {
  ui_theme_set_active(theme);ui_theme_set_density(density);ui_theme_set_accessibility((ui_accessibility_t){.large_text=large});
  lv_display_set_resolution(d,(int[]){1024,640,480}[size],size?400:600);
  ui_global_estop_set_printer_name("Very long configured printer name for readable recovery target");
  ui_global_estop_show_restart_confirmation();lv_obj_update_layout(lv_layer_top());
  lv_obj_t *title=find(lv_layer_top(),"Restart Klipper?");assert(title);lv_obj_t *popup=lv_obj_get_parent(title);inside(popup,lv_layer_top());
  for(uint32_t i=0;i<lv_obj_get_child_count(popup);i++)inside(lv_obj_get_child(popup,i),popup);
  lv_obj_t *footer=lv_obj_get_child(popup,-1);labels(footer);
  assert(lv_obj_get_width(popup)<=lv_display_get_horizontal_resolution(d)-32);
  assert(lv_obj_get_height(popup)<=lv_display_get_vertical_resolution(d)-32);
  lv_obj_t *body=lv_obj_get_child(popup,1);assert(lv_obj_get_height(body)>50 && lv_obj_has_flag(body,LV_OBJ_FLAG_SCROLLABLE));
  assert(lv_obj_get_style_border_side(title,0)==LV_BORDER_SIDE_BOTTOM&&lv_obj_get_scrollbar_mode(body)==LV_SCROLLBAR_MODE_OFF);
  lv_obj_scroll_to_y(body,lv_obj_get_scroll_y(body)+lv_obj_get_scroll_bottom(body),LV_ANIM_OFF);
  lv_obj_update_layout(popup);assert(lv_obj_get_scroll_bottom(body)<=1);
  lv_obj_t *message=lv_obj_get_child(body,-1);lv_area_t ma,ba;lv_obj_get_coords(message,&ma);lv_obj_get_coords(body,&ba);assert(ma.y2<=ba.y2);
  if(theme==UI_THEME_STUDIO_DARK && density==1 && !size)screenshot(large?"recovery-studio-large":"recovery-studio");
  unsigned before=stop_calls;ui_global_estop_set_printer_name("Other printer");assert(!find(lv_layer_top(),"Restart Klipper?"));assert(stop_calls==before);
  ui_global_estop_show_restart_confirmation();title=find(lv_layer_top(),"Restart Klipper?");assert(title);lv_obj_delete(lv_obj_get_parent(title));
  ui_global_estop_show_restart_confirmation();lv_obj_t *cancel=find(lv_layer_top(),LV_SYMBOL_CLOSE " Cancel");assert(cancel);click(lv_obj_get_parent(cancel));assert(!find(lv_layer_top(),"Restart Klipper?"));
 }
 lv_display_set_resolution(d,1024,600);
 puts("PASS: native Studio and Operator Dashboard bounds/text across densities and large text, thermal unknowns, print action routes/states, eight navigation routes, fixed page roots, E-stop recreation and repeated teardown");return 0;
}
