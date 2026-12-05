#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "custom_theme.h"
#include "moonraker.h"
#include "ui_devices.h"
#include "ui_endstop_status.h"
static bool reject_devices_timer;
static lv_timer_t *devices_test_timer(lv_timer_cb_t cb,uint32_t period,void *data)
{
 return reject_devices_timer ? NULL : lv_timer_create(cb,period,data);
}
#define lv_timer_create devices_test_timer
#include "ui_devices_catalog_view.c"
#undef lv_timer_create
static device_descriptor_t entries[96];static device_catalog_status_t status;
static moonraker_state_t state;
static uint32_t owner_generation=1;
uint32_t moonraker_config_generation(void){return owner_generation;}
static unsigned timer_count(void){unsigned n=0;for(lv_timer_t*t=lv_timer_get_next(NULL);t;t=lv_timer_get_next(t))n++;return n;}
void device_catalog_controller_status(device_catalog_status_t*out){*out=status;}
bool device_catalog_controller_get_with_generation(size_t i,device_descriptor_t*out,uint32_t *generation){
 *generation=status.generation;
 if(i>=status.stored_count)return false;
 *out=entries[i];return true;
}
bool device_catalog_controller_has_live_value_source(const char*n){(void)n;return true;}
const char*device_catalog_kind_label(device_kind_t k){const char*names[]={"THERMAL","AIR","POWER","SENSOR","OUTPUT","MOTION","OTHER"};return names[k];}
void moonraker_state_snapshot(moonraker_state_t*out){*out=state;}
void moonraker_filament_state_snapshot(moonraker_filament_state_t*out){memset(out,0,sizeof(*out));}
bool custom_theme_color_override(uint32_t a,uint32_t b,uint32_t c,uint32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_metric_override(int32_t a,int32_t b,int32_t c,int32_t *d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_accent_override(uint8_t a,uint32_t *b){(void)a;(void)b;return false;}
bool custom_theme_surface_opacity(uint8_t *a){(void)a;return false;}
static uint16_t raster[1024*600];static int width=1024;
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){uint16_t *v=(uint16_t*)p;for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++)raster[y*width+x]=*v++;lv_display_flush_ready(d);}
static void snapshot(int theme,const char *name){const char *folder=getenv("DEVICES_SCREENSHOTS");if(!folder)return;lv_refr_now(NULL);char path[512];snprintf(path,sizeof(path),"%s/%s-theme%d.ppm",folder,name,theme);FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n1024 600\n255\n");for(int i=0;i<1024*600;i++){uint16_t v=raster[i];unsigned char c[3]={(v>>11)*255/31,((v>>5)&63)*255/63,(v&31)*255/31};fwrite(c,1,3,f);}fclose(f);}
static void inside(lv_obj_t *child,lv_obj_t *parent){lv_area_t a,b;lv_obj_get_coords(child,&a);lv_obj_get_coords(parent,&b);if(!(a.x1>=b.x1&&a.x2<=b.x2&&a.y1>=b.y1&&a.y2<=b.y2)){fprintf(stderr,"outside %d,%d..%d,%d vs %d,%d..%d,%d\n",a.x1,a.y1,a.x2,a.y2,b.x1,b.y1,b.x2,b.y2);abort();}}

static void single(lv_obj_t*l,bool require_fit){lv_obj_update_layout(l);const lv_font_t*f=lv_obj_get_style_text_font(l,0);assert(lv_obj_get_height(l)==f->line_height);if(require_fit){lv_point_t n;lv_text_get_size(&n,lv_label_get_text(l),f,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);assert(n.x<=lv_obj_get_width(l));}}
static unsigned graph_calls,endstop_calls,endstop_closes;
static void open_graphs(void){graph_calls++;}
void ui_endstop_status_show(void){endstop_calls++;}
void ui_endstop_status_close(void){endstop_closes++;}
static lv_obj_t *find(lv_obj_t *o,const char *text){if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),text))return o;for(uint32_t i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *found=find(lv_obj_get_child(o,i),text);if(found)return found;}return NULL;}
static lv_point_t touch;static bool pressed;
static void tap_at(lv_indev_t *i,int x,int y);

static void read_touch(lv_indev_t *i,lv_indev_data_t *d){(void)i;d->point=touch;d->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static void tap_at(lv_indev_t *i,int x,int y){touch=(lv_point_t){x,y};pressed=true;lv_indev_read(i);pressed=false;lv_indev_read(i);}
static void tap(lv_indev_t *i,lv_obj_t *button){lv_area_t a;lv_obj_get_coords(button,&a);touch=(lv_point_t){(a.x1+a.x2)/2,(a.y1+a.y2)/2};pressed=true;lv_indev_read(i);pressed=false;lv_indev_read(i);}
int main(void){lv_init();lv_display_t*d=lv_display_create(1024,600);static uint8_t pixels[1024*50*2];lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);
lv_indev_t *pointer=lv_indev_create();lv_indev_set_type(pointer,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(pointer,read_touch);
ui_devices_catalog_state_t storage={0};s_devices=&storage;
for(int theme=0;theme<5;theme++)for(int density=0;density<3;density++)for(int large=0;large<2;large++){
state.moonraker_ok=true;state.live_data_ok=true;strcpy(state.printer_state,"ready");
ui_theme_set_active(theme);ui_theme_set_density(density);ui_theme_set_accessibility((ui_accessibility_t){.large_text=large});memset(&status,0,sizeof(status));status.discovered=true;status.stored_count=status.total_object_count=96;status.kind_count[DEVICE_KIND_THERMAL]=96;status.generation++;
for(int i=0;i<96;i++){snprintf(entries[i].display_name,sizeof(entries[i].display_name),"Extruder chamber temperature sensor %d",i);snprintf(entries[i].object_name,sizeof(entries[i].object_name),"temperature_sensor chamber_%d",i);entries[i].kind=DEVICE_KIND_THERMAL;entries[i].live_value_valid=true;strcpy(entries[i].live_value,"205.0 / 205.0 C  ACTIVE");}
lv_obj_t*root=lv_obj_create(lv_screen_active());lv_obj_remove_style_all(root);lv_obj_set_size(root,ui_theme_is_studio()?976:854,ui_theme_is_studio()?424:528);lv_obj_t*banner=lv_label_create(root);lv_obj_set_width(banner,190);ui_devices_catalog_view_create(root,banner);lv_obj_update_layout(root);
if(theme==UI_THEME_OPERATOR){
 assert(!lv_obj_has_flag(s_devices->filter_strip,LV_OBJ_FLAG_SCROLLABLE));
 assert(lv_obj_get_scroll_right(s_devices->filter_strip)==0);
 for(unsigned i=0;i<8;i++){
  lv_obj_t *button=s_devices->filter_buttons[i];inside(button,s_devices->filter_strip);
  lv_area_t a;lv_obj_get_coords(button,&a);
  for(unsigned j=0;j<i;j++){lv_area_t b;lv_obj_get_coords(s_devices->filter_buttons[j],&b);assert(a.x2<b.x1||b.x2<a.x1||a.y2<b.y1||b.y2<a.y1);}
 }
 lv_area_t filters,list,footer;lv_obj_get_coords(s_devices->filter_strip,&filters);lv_obj_get_coords(s_devices->list,&list);lv_obj_get_coords(s_devices->previous_button,&footer);
 assert(filters.y2<list.y1&&list.y2<footer.y1);
 inside(s_devices->rows[3].card,s_devices->list);
}
for(int i=0;i<8;i++){lv_obj_t*b=s_devices->filter_buttons[i];assert(lv_obj_get_height(b)>=44);if(ui_theme_is_studio())inside(b,s_devices->filter_strip);single(lv_obj_get_child(b,0),true);}
for(int i=0;i<12;i++){lv_obj_t*card=s_devices->rows[i].card;assert(card);lv_obj_t*labels[]={s_devices->rows[i].name,s_devices->rows[i].object,s_devices->rows[i].kind,s_devices->rows[i].value};for(int j=0;j<4;j++){single(labels[j],j>=2);inside(labels[j],card);}lv_area_t a,b;lv_obj_get_coords(labels[2],&a);lv_obj_get_coords(labels[3],&b);assert(a.x2<b.x1);}
if(ui_theme_is_studio()){inside(s_devices->filter_strip,root);inside(s_devices->list,root);inside(s_devices->previous_button,root);inside(s_devices->next_button,root);assert(lv_obj_get_width(s_devices->list)==792 && lv_obj_get_height(s_devices->list)==320 && lv_obj_has_flag(s_devices->list,LV_OBJ_FLAG_SCROLLABLE));assert(s_devices->page_count==8);
lv_obj_scroll_to_y(s_devices->list,10000,LV_ANIM_OFF);lv_obj_update_layout(root);inside(s_devices->rows[11].card,s_devices->list);assert(lv_obj_get_scroll_y(s_devices->list)>0);
lv_obj_send_event(s_devices->next_button,LV_EVENT_CLICKED,NULL);lv_obj_update_layout(root);assert(s_devices->page_index==1 && lv_obj_get_scroll_y(s_devices->list)==0);assert(strstr(lv_label_get_text(s_devices->rows[0].name),"sensor 12"));}
if(ui_theme_is_studio()){
 lv_obj_scroll_to_y(s_devices->list,0,LV_ANIM_OFF);lv_obj_update_layout(root);
 inside(s_devices->rows[5].card,s_devices->list);
 for(unsigned i=0;i<12;i++){
  lv_obj_t *entry=s_devices->rows[i].card;
  assert(lv_obj_get_style_radius(entry,0)==0 && lv_obj_get_style_shadow_width(entry,0)==0);
  assert(lv_obj_get_style_border_side(entry,0)==LV_BORDER_SIDE_BOTTOM);
  assert(lv_color_eq(lv_obj_get_style_border_color(entry,0),UI_BORDER));
 }
}
assert(lv_obj_get_scrollbar_mode(s_devices->list)==LV_SCROLLBAR_MODE_OFF);
lv_obj_t *value=s_devices->rows[0].value;
assert(strstr(lv_label_get_text(value),"205.0"));
state.moonraker_ok=false;devices_refresh_timer_cb(s_devices->refresh_timer);assert(strstr(lv_label_get_text(banner),"Printer offline"));assert(!strcmp(lv_label_get_text(value),"Unavailable"));
state.moonraker_ok=true;strcpy(state.printer_state,"shutdown");devices_refresh_timer_cb(s_devices->refresh_timer);assert(strstr(lv_label_get_text(banner),"Printer needs attention"));assert(!strcmp(lv_label_get_text(value),"Unavailable"));
strcpy(state.printer_state,"printing");ui_devices_live_values_update();assert(strstr(lv_label_get_text(value),"205.0"));
 strcpy(state.printer_state,"ready");
 status.generation++;
 ui_devices_live_values_update();assert(!strcmp(lv_label_get_text(value),"Unavailable"));
 devices_refresh_timer_cb(s_devices->refresh_timer);
 assert(strstr(lv_label_get_text(value),"205.0"));
status.discovered=false;status.stored_count=0;status.kind_count[DEVICE_KIND_THERMAL]=0;status.generation++;
devices_refresh_timer_cb(s_devices->refresh_timer);
assert(!strcmp(lv_label_get_text(s_devices->pagination_label),"Awaiting catalog"));
assert(lv_obj_has_state(s_devices->next_button,LV_STATE_DISABLED));
status.discovered=true;status.truncated=true;status.total_object_count=110;
status.stored_count=status.kind_count[DEVICE_KIND_THERMAL]=96;status.generation++;
devices_refresh_timer_cb(s_devices->refresh_timer);
assert(strstr(lv_label_get_text(banner),"96 of 110"));
lv_obj_send_event(s_devices->filter_buttons[DEVICE_FILTER_AIR],LV_EVENT_CLICKED,NULL);
assert(strstr(lv_label_get_text(s_devices->empty),"displayed catalog"));
assert(!strcmp(lv_label_get_text(s_devices->pagination_label),"No matching devices"));
lv_obj_send_event(s_devices->filter_buttons[DEVICE_FILTER_ALL],LV_EVENT_CLICKED,NULL);
lv_obj_send_event(s_devices->next_button,LV_EVENT_CLICKED,NULL);
lv_obj_scroll_to_y(s_devices->list,200,LV_ANIM_OFF);lv_obj_update_layout(root);
assert(s_devices->page_index==1 && lv_obj_get_scroll_y(s_devices->list)>0);
status.stored_count=status.kind_count[DEVICE_KIND_THERMAL]=12;status.generation++;
devices_refresh_timer_cb(s_devices->refresh_timer);lv_obj_update_layout(root);
assert(!s_devices->page_index && !lv_obj_get_scroll_y(s_devices->list));
owner_generation++;ui_devices_live_values_update();assert(!strcmp(lv_label_get_text(value),"Unavailable"));
devices_refresh_timer_cb(s_devices->refresh_timer);assert(lv_obj_has_flag(s_devices->rows[0].card,LV_OBJ_FLAG_HIDDEN));assert(s_devices->empty && strstr(lv_label_get_text(s_devices->empty),"Reopen Devices"));
assert(!strcmp(lv_label_get_text(s_devices->pagination_label),"Printer changed"));
assert(lv_obj_has_state(s_devices->filter_buttons[DEVICE_FILTER_AIR],LV_STATE_DISABLED));
if(density==1&&large){snapshot(theme,"devices");}status.stored_count=0;status.generation++;ui_devices_catalog_view_refresh();lv_obj_update_layout(root);assert(s_devices->empty);inside(s_devices->empty,s_devices->list);ui_devices_catalog_view_close();assert(!s_devices->refresh_timer&&!s_devices->root);lv_obj_delete(root);
status.stored_count=status.kind_count[DEVICE_KIND_THERMAL]=96;status.generation++;ui_devices_show(open_graphs);root=s_devices->root;assert(root);lv_obj_update_layout(root);
lv_obj_t *graph_label=find(root,ui_theme_is_studio()?"Graphs":"Telemetry");
lv_obj_t *endstop_label=find(root,"Endstops");assert(graph_label && endstop_label);
lv_obj_t *graphs=lv_obj_get_parent(graph_label),*endstops=lv_obj_get_parent(endstop_label);
lv_obj_t *header=lv_obj_get_parent(graphs);
for(unsigned i=0;i<lv_obj_get_child_count(header);i++){
 lv_obj_t *a=lv_obj_get_child(header,i);if(lv_obj_has_flag(a,LV_OBJ_FLAG_HIDDEN))continue;inside(a,header);
 lv_area_t aa;lv_obj_get_coords(a,&aa);
 for(unsigned j=i+1;j<lv_obj_get_child_count(header);j++){
  lv_obj_t *b=lv_obj_get_child(header,j);if(lv_obj_has_flag(b,LV_OBJ_FLAG_HIDDEN))continue;
  lv_area_t bb;lv_obj_get_coords(b,&bb);assert(aa.x2<bb.x1||aa.x1>bb.x2||aa.y2<bb.y1||aa.y1>bb.y2);
 }
}
inside(graphs,lv_obj_get_parent(graphs));inside(endstops,lv_obj_get_parent(endstops));inside(graphs,root);inside(endstops,root);
if(ui_theme_is_studio()){inside(graph_label,graphs);inside(endstop_label,endstops);single(graph_label,true);single(endstop_label,true);}
assert(lv_obj_get_height(graphs)>=44&&lv_obj_get_height(endstops)>=44);unsigned before=graph_calls;tap(pointer,graphs);assert(graph_calls==before+1);before=endstop_calls;tap(pointer,endstops);assert(endstop_calls==before+1);
before=graph_calls;
lv_obj_add_state(graphs,LV_STATE_DISABLED);
lv_obj_send_event(graphs,LV_EVENT_CLICKED,NULL);assert(graph_calls==before);
lv_obj_remove_state(graphs,LV_STATE_DISABLED);
before=endstop_calls;
lv_obj_add_state(endstops,LV_STATE_DISABLED);
lv_obj_send_event(endstops,LV_EVENT_CLICKED,NULL);assert(endstop_calls==before);
lv_obj_remove_state(endstops,LV_STATE_DISABLED);
lv_obj_t *foreign=lv_button_create(root);
lv_obj_add_event_cb(foreign,devices_page_event_cb,LV_EVENT_CLICKED,(void *)(intptr_t)1);
lv_obj_add_event_cb(foreign,devices_filter_event_cb,LV_EVENT_CLICKED,(void *)(intptr_t)DEVICE_FILTER_AIR);
lv_obj_send_event(foreign,LV_EVENT_CLICKED,NULL);
assert(!s_devices->page_index&&s_devices->filter==DEVICE_FILTER_ALL);
lv_obj_delete(foreign);
/* Use native pointer hit testing for categories and pagination, not only
 * synthetic LV_EVENT_CLICKED. Zero-count categories remain inspectable. */
for(unsigned selected=0;selected<8;selected++){
 lv_obj_t *button=s_devices->filter_buttons[selected];
 lv_obj_scroll_to_view(button,LV_ANIM_OFF);lv_obj_update_layout(root);
 tap(pointer,button);lv_obj_update_layout(root);
 assert(s_devices->filter==(device_filter_t)selected && s_devices->page_index==0);
 if(ui_theme_is_studio()||theme==UI_THEME_OPERATOR)for(unsigned i=0;i<8;i++){
  lv_obj_t *b=s_devices->filter_buttons[i];
  assert(lv_obj_has_state(b,LV_STATE_CHECKED)==(i==selected));
  lv_style_value_t checked_fill;
  assert(lv_obj_get_local_style_prop(b,LV_STYLE_BG_COLOR,&checked_fill,LV_STATE_CHECKED)==LV_STYLE_RES_FOUND);
  assert(lv_color_eq(checked_fill.color,UI_CONTROL));
  if(ui_theme_is_studio()){assert(lv_obj_get_style_radius(b,0)==0);
  assert(lv_obj_get_style_border_side(b,0)==LV_BORDER_SIDE_BOTTOM);}
 }
}
lv_obj_scroll_to_view(s_devices->filter_buttons[0],LV_ANIM_OFF);lv_obj_update_layout(root);
tap(pointer,s_devices->filter_buttons[0]);lv_obj_update_layout(root);
assert(s_devices->filter==DEVICE_FILTER_ALL && lv_obj_has_state(s_devices->previous_button,LV_STATE_DISABLED));
tap(pointer,s_devices->previous_button);assert(s_devices->page_index==0);
tap(pointer,s_devices->next_button);lv_obj_update_layout(root);assert(s_devices->page_index==1);
assert(!lv_obj_has_state(s_devices->previous_button,LV_STATE_DISABLED));
tap(pointer,s_devices->previous_button);lv_obj_update_layout(root);assert(s_devices->page_index==0);
if(ui_theme_is_studio())for(unsigned i=0;i<7;i++){
 lv_area_t a;lv_obj_get_coords(s_devices->filter_buttons[i],&a);
 tap_at(pointer,(a.x1+a.x2)/2,a.y2-1);lv_obj_update_layout(root);
 assert(s_devices->filter==(device_filter_t)i);
}
tap(pointer,s_devices->filter_buttons[0]);lv_obj_update_layout(root);
if(ui_theme_is_studio()||theme==UI_THEME_OPERATOR){
 assert(devices_page_size()==12&&s_devices->page_count==8);
 assert(lv_obj_has_flag(s_devices->list,LV_OBJ_FLAG_SCROLLABLE));
 lv_area_t area;lv_obj_get_coords(s_devices->list,&area);
 touch=(lv_point_t){(area.x1+area.x2)/2,area.y2-10};pressed=true;lv_indev_read(pointer);
 for(int i=1;i<=6;i++){touch.y=area.y2-10-i*20;lv_indev_read(pointer);}
 pressed=false;lv_indev_read(pointer);lv_obj_update_layout(root);
 assert(lv_obj_get_scroll_y(s_devices->list)>0);
 lv_obj_scroll_to_y(s_devices->list,10000,LV_ANIM_OFF);lv_obj_update_layout(root);
 inside(s_devices->rows[11].card,s_devices->list);
 lv_obj_scroll_to_y(s_devices->list,0,LV_ANIM_OFF);lv_obj_update_layout(root);
 for(size_t page=0;page<8;page++){
  assert(s_devices->page_index==page);
  char name[64];snprintf(name,sizeof(name),"sensor %u",(unsigned)(page*12));
  assert(strstr(lv_label_get_text(s_devices->rows[0].name),name));
  tap(pointer,s_devices->next_button);lv_obj_update_layout(root);
  assert(!lv_obj_get_scroll_y(s_devices->list));
 }
 assert(s_devices->page_index==7&&lv_obj_has_state(s_devices->next_button,LV_STATE_DISABLED));
 for(size_t page=7;page>0;page--){tap(pointer,s_devices->previous_button);lv_obj_update_layout(root);assert(s_devices->page_index==page-1);}
 assert(lv_obj_has_state(s_devices->previous_button,LV_STATE_DISABLED));
}
if(density==1&&large)snapshot(theme,"devices-header");
ui_devices_show(open_graphs);assert(root==s_devices->root);before=endstop_closes;ui_devices_hide();assert(!s_devices->root && !s_devices->refresh_timer && endstop_closes==before+1);
unsigned timers=timer_count();
for(int cycle=0;cycle<5;cycle++){
 ui_devices_show(open_graphs);root=s_devices->root;assert(root && s_devices->refresh_timer);
 lv_obj_delete(root);assert(!s_devices->root&&!s_devices->refresh_timer);assert(timer_count()==timers);
 ui_devices_catalog_view_refresh();ui_devices_live_values_update();ui_devices_hide();
 ui_devices_show(open_graphs);owner_generation++;
 before=graph_calls;lv_obj_t *button=lv_obj_get_parent(find(s_devices->root,ui_theme_is_studio()?"Graphs":"Telemetry"));lv_obj_send_event(button,LV_EVENT_CLICKED,NULL);assert(graph_calls==before);
 ui_devices_show(open_graphs);assert(s_devices->owner_generation==owner_generation);ui_devices_hide();assert(timer_count()==timers);
}
reject_devices_timer=true;ui_devices_show(open_graphs);reject_devices_timer=false;
assert(s_devices->root&&!s_devices->refresh_timer);
assert(strstr(lv_label_get_text(s_devices->banner_status),"Snapshot only"));
root=s_devices->root;ui_devices_show(open_graphs);assert(root==s_devices->root);
assert(s_devices->refresh_timer&&!strstr(lv_label_get_text(s_devices->banner_status),"Snapshot only"));
ui_devices_hide();assert(timer_count()==timers);
/* Live labels and their owner may also be retired independently. */
root=lv_obj_create(lv_screen_active());value=lv_label_create(root);ui_devices_live_values_init(root);ui_devices_live_values_register(0,value,0,status.generation);lv_obj_delete(value);ui_devices_live_values_update();lv_obj_delete(root);ui_devices_live_values_update();ui_devices_live_values_close();
}
s_devices=NULL;puts("PASS: Devices category counts, complete readings/bounds, native category and near-edge selection, checked theme colors, disabled Previous and Next/Previous routes, Graphs/Endstops pointer routes, offline/profile guards and teardown across five themes/densities/text sizes");return 0;}
