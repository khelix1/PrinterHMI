#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "custom_theme.h"
#include "lvgl.h"
static bool reject_history_timer;
static lv_timer_t *history_test_timer(lv_timer_cb_t cb,uint32_t period,void *data)
{
 return reject_history_timer ? NULL : lv_timer_create(cb,period,data);
}
#define lv_timer_create history_test_timer
#include "ui_event_history_popup.c"
#undef lv_timer_create
static uint16_t raster[1024*600];
static size_t event_count;
static uint32_t sequence;
static unsigned read_hook,clear_hook;
bool custom_theme_color_override(uint32_t a,uint32_t b,uint32_t c,uint32_t*d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_metric_override(int32_t a,int32_t b,int32_t c,int32_t*d){(void)a;(void)b;(void)c;(void)d;return false;}
bool custom_theme_accent_override(uint8_t a,uint32_t*b){(void)a;(void)b;return false;}
bool custom_theme_surface_opacity(uint8_t*a){(void)a;return false;}
bool operator_event_log_snapshot(operator_event_t events[OPERATOR_EVENT_LOG_CAPACITY], size_t known_count, uint32_t known_latest, size_t *count)
{
    unsigned hook=read_hook;read_hook=0;
    if(hook==1)ui_event_history_popup_close();
    if(hook==2){ui_event_history_popup_close();ui_event_history_popup_show();}
    if(hook==3)refresh_timer_cb(NULL);
    if(hook==4)lv_obj_delete(s_list);
    *count=event_count;
    if(known_count==event_count && known_latest==(event_count?sequence:0))return false;
    for(size_t i=0;i<event_count;i++){
        uint32_t id=sequence-(uint32_t)(event_count-1-i);
        events[i]=(operator_event_t){.sequence=id,.uptime_seconds=id,.level=id%3};
        snprintf(events[i].message,sizeof(events[i].message),"Sermoon D1: connection or command needs review. A complete long event message stays readable with large text.");
    }
    return true;
}
void operator_event_log_clear(void){event_count=0;if(clear_hook){clear_hook=0;ui_event_history_popup_close();}}
static void inside(lv_obj_t *child,lv_obj_t *parent)
{
    lv_area_t a,b;lv_obj_get_coords(child,&a);lv_obj_get_coords(parent,&b);
    assert(a.x1>=b.x1&&a.x2<=b.x2&&a.y1>=b.y1&&a.y2<=b.y2);
}
static void flush(lv_display_t *display,const lv_area_t *area,uint8_t *pixels)
{
    uint16_t *values=(uint16_t *)pixels;int width=lv_display_get_horizontal_resolution(display);
    for(int y=area->y1;y<=area->y2;y++)for(int x=area->x1;x<=area->x2;x++)raster[y*width+x]=*values++;
    lv_display_flush_ready(display);
}
static void capture(int theme)
{
    const char *folder=getenv("EVENT_HISTORY_SCREENSHOTS");if(!folder)return;
    s_programmatic_scroll=true;lv_obj_scroll_to_y(s_list,0,LV_ANIM_OFF);s_programmatic_scroll=false;lv_refr_now(NULL);
    char path[512];snprintf(path,sizeof(path),"%s/history-theme%d.ppm",folder,theme);
    FILE *file=fopen(path,"wb");assert(file);fprintf(file,"P6\n1024 600\n255\n");
    for(unsigned i=0;i<1024*600;i++) {
        uint16_t v=raster[i];unsigned char color[3]={(v>>11)*255/31,((v>>5)&63)*255/63,(v&31)*255/31};
        fwrite(color,1,3,file);
    }
    fclose(file);
}
static void check_layout(void)
{
    s_programmatic_scroll=true;
    lv_obj_update_layout(s_popup);inside(s_popup,lv_screen_active());
    assert(lv_obj_get_style_border_side(lv_obj_get_child(s_popup,0),0)==LV_BORDER_SIDE_BOTTOM);
    lv_obj_t *footer=lv_obj_get_child(s_popup,2);
    inside(footer,s_popup);inside(s_list,s_popup);
    for(unsigned i=0;i<lv_obj_get_child_count(footer);i++) {
        lv_obj_t *button=lv_obj_get_child(footer,i),*label=lv_obj_get_child(button,0);
        inside(button,footer);inside(label,button);assert(lv_obj_get_height(button)==48);
        lv_area_t a,b;lv_obj_get_coords(button,&a);lv_obj_get_coords(label,&b);
        assert(abs(a.x1+a.x2-b.x1-b.x2)<=2&&abs(a.y1+a.y2-b.y1-b.y2)<=2);
        assert(lv_obj_get_style_text_align(label,0)==LV_TEXT_ALIGN_CENTER);
        assert(lv_obj_get_style_text_font(label,0)->line_height>=UI_FONT_BODY->line_height);
    }
    lv_area_t before,after;lv_obj_get_coords(footer,&before);
    lv_obj_scroll_to_y(s_list,0,LV_ANIM_OFF);lv_obj_update_layout(s_popup);
    lv_obj_t *row=lv_obj_get_child(s_list,0);
    for(unsigned i=0;i<lv_obj_get_child_count(row);i++)inside(lv_obj_get_child(row,i),row);
    lv_obj_scroll_to_y(s_list,lv_obj_get_scroll_bottom(s_list),LV_ANIM_OFF);
    lv_obj_update_layout(s_popup);assert(lv_obj_get_scroll_bottom(s_list)<=1);
    lv_obj_get_coords(footer,&after);assert(!memcmp(&before,&after,sizeof(before)));
    s_programmatic_scroll=false;
}
int main(void)
{
    lv_init();lv_display_t *display=lv_display_create(1024,600);
    static uint8_t buffer[1024*40*2];lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display,flush);
    for(int theme=0;theme<5;theme++)for(int density=0;density<3;density++)for(int large=0;large<2;large++)
    for(int viewport=0;viewport<3;viewport++) {
        lv_display_set_resolution(display,viewport==0?1024:viewport==1?640:480,viewport==2?400:600);
        ui_theme_set_active(theme);ui_theme_set_density(density);
        ui_theme_set_accessibility((ui_accessibility_t){.large_text=large});
        event_count=0;sequence=100;ui_event_history_popup_show();assert(s_popup&&s_list&&s_refresh_timer);
        check_layout();assert(lv_obj_get_child_count(s_list)==1);
        event_count=40;refresh_timer_cb(s_refresh_timer);check_layout();assert(lv_obj_get_child_count(s_list)==40);
        if(viewport==0&&density==1&&large)capture(theme);
        lv_obj_t *first=lv_obj_get_child(s_list,0);refresh_timer_cb(s_refresh_timer);assert(first==lv_obj_get_child(s_list,0));
        lv_obj_send_event(s_list,LV_EVENT_SCROLL_BEGIN,NULL);
        assert(!s_follow_live&&lv_obj_has_state(s_follow_button,LV_STATE_CHECKED));lv_obj_scroll_to_y(s_list,0,LV_ANIM_OFF);
        sequence++;refresh_timer_cb(s_refresh_timer);assert(s_rendered_sequence==100&&first==lv_obj_get_child(s_list,0));
        ui_event_history_popup_show();assert(!s_follow_live&&first==lv_obj_get_child(s_list,0));
        lv_obj_t *retained=lv_obj_get_child(s_list,1);
        lv_obj_t *old_latest=lv_obj_get_child(s_list,-1);
        follow_cb(NULL);assert(retained==lv_obj_get_child(s_list,0)&&old_latest==lv_obj_get_child(s_list,38));
        assert(s_follow_live&&s_rendered_sequence==101&&!lv_obj_has_state(s_follow_button,LV_STATE_CHECKED));check_layout();
        lv_obj_t *before_gap=lv_obj_get_child(s_list,0);
        lv_obj_set_user_data(before_gap,before_gap);
        sequence+=40;refresh_timer_cb(s_refresh_timer);
        assert(s_rendered_sequence==141 && lv_obj_get_child_count(s_list)==40);
        assert(!lv_obj_get_user_data(lv_obj_get_child(s_list,0)));
        lv_obj_delete(lv_obj_get_child(s_list,0));refresh_timer_cb(NULL);
        assert(lv_obj_get_child_count(s_list)==40&&s_rendered_sequence==141);
        clear_cb(NULL);assert(s_clear_review&&event_count==40);
        lv_obj_t *review=s_clear_review;clear_cb(NULL);assert(s_clear_review==review);
        clear_cancel_cb(NULL);assert(!s_clear_review&&event_count==40);
        clear_cb(NULL);lv_obj_add_state(s_clear_accept,LV_STATE_DISABLED);clear_accept_cb(NULL);
        assert(s_clear_review&&event_count==40);lv_obj_remove_state(s_clear_accept,LV_STATE_DISABLED);
        clear_accept_cb(NULL);assert(!event_count&&!s_clear_review&&lv_obj_get_child_count(s_list)==1);check_layout();
        lv_obj_delete(s_popup);assert(!s_popup&&!s_list&&!s_refresh_timer&&!s_follow_button);
        event_count=2;sequence++;ui_event_history_popup_show();read_hook=1;sequence++;refresh_timer_cb(NULL);assert(!s_popup&&!s_list&&!s_refresh_timer);
        ui_event_history_popup_show();read_hook=2;sequence++;refresh_timer_cb(NULL);assert(s_popup&&s_list&&s_refresh_timer);refresh_timer_cb(NULL);assert(lv_obj_get_child_count(s_list)==2);
        read_hook=3;sequence++;refresh_timer_cb(NULL);assert(s_popup&&s_list);read_hook=4;sequence++;refresh_timer_cb(NULL);assert(s_popup&&!s_list&&!s_refresh_timer);
        ui_event_history_popup_show();assert(s_popup&&s_list&&s_refresh_timer);
        lv_obj_delete(s_follow_button);assert(!s_follow_button);follow_cb(NULL);refresh_timer_cb(NULL);clear_hook=1;clear_cb(NULL);clear_accept_cb(NULL);assert(!s_popup&&!s_list&&!s_refresh_timer);
        ui_event_history_popup_show();clear_cb(NULL);ui_event_history_popup_close();assert(!s_popup&&!s_refresh_timer&&!s_clear_review);
    }
    event_count=2;sequence++;
    reject_history_timer=true;ui_event_history_popup_show();reject_history_timer=false;
    assert(s_popup&&!s_refresh_timer&&!strcmp(lv_label_get_text(lv_obj_get_child(s_follow_button,0)),"Refresh"));
    event_count=3;sequence++;follow_cb(NULL);assert(lv_obj_get_child_count(s_list)==3);
    ui_event_history_popup_close();ui_event_history_popup_show();
    assert(s_refresh_timer&&!strcmp(lv_label_get_text(lv_obj_get_child(s_follow_button,0)),"Hold"));
    ui_event_history_popup_close();
    lv_display_delete(display);lv_deinit();
    puts("PASS: Event History five themes, densities/text sizes/viewports, centered pinned actions, complete rows, Hold/Follow, ring replacement, clear and deletion cleanup");
    return 0;
}
