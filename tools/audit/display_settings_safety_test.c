#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lvgl.h"
static bool reject_sleep_timer;
static lv_timer_t *sleep_test_timer(lv_timer_cb_t cb,uint32_t period,void *data)
{
    return reject_sleep_timer ? NULL : lv_timer_create(cb,period,data);
}
#define lv_timer_create sleep_test_timer
#include "ui_settings.c"
#undef lv_timer_create
const char *timezone_config_selected_label(void){return "Central Europe";}
static bool fail_brightness,fail_off,fail_open,fail_set,fail_commit;
static unsigned hardware_sets,hardware_offs,commits,warnings,reboot_reviews;
static int hardware_brightness=100;
static uint8_t stored_brightness=100,stored_sleep,staged_brightness,staged_sleep;
static void (*hardware_hook)(void),(*storage_hook)(void);
static void hook(void (**slot)(void)){if(*slot){void(*call)(void)=*slot;*slot=NULL;call();}}
const char *esp_err_to_name(esp_err_t error){return error==ESP_OK?"OK":"FAIL";}
esp_err_t bsp_display_brightness_set(int value){hardware_sets++;hook(&hardware_hook);if(fail_brightness)return ESP_FAIL;hardware_brightness=value;return ESP_OK;}
esp_err_t bsp_display_backlight_off(void){hardware_offs++;hook(&hardware_hook);if(fail_off)return ESP_FAIL;hardware_brightness=0;return ESP_OK;}
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *handle){assert(!strcmp(name,"display"));if(fail_open)return ESP_FAIL;*handle=mode;staged_brightness=stored_brightness;staged_sleep=stored_sleep;return ESP_OK;}
esp_err_t nvs_get_u8(nvs_handle_t handle,const char *key,uint8_t *value){assert(handle==NVS_READONLY);*value=!strcmp(key,"brightness")?stored_brightness:stored_sleep;return ESP_OK;}
esp_err_t nvs_set_u8(nvs_handle_t handle,const char *key,uint8_t value){assert(handle==NVS_READWRITE);if(fail_set)return ESP_FAIL;if(!strcmp(key,"brightness"))staged_brightness=value;else{assert(!strcmp(key,"sleep_min"));staged_sleep=value;}return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t handle){assert(handle==NVS_READWRITE);commits++;hook(&storage_hook);if(fail_commit)return ESP_FAIL;stored_brightness=staged_brightness;stored_sleep=staged_sleep;return ESP_OK;}
void nvs_close(nvs_handle_t handle){(void)handle;}
void ui_toast_show(ui_status_kind_t kind,const char *title,const char *detail){assert(kind==UI_STATUS_WARNING&&title&&detail);warnings++;}
void ui_apply_surface_role(lv_obj_t *object,ui_surface_role_t role){(void)object;(void)role;}
void ui_toast_preferences_close(void){}
void ui_appearance_popups_close_all(void){}
void ui_settings_popups_close_all(void){}
void ui_settings_popups_show_reboot(void){reboot_reviews++;}
void ui_settings_backup_popup_close(void){}
void ui_about_popup_close(void){}
void settings_system_info_unbind(void){}
void settings_system_info_refresh(void){}
void ui_shell_raise(void){}
static bool estimate_store_ok=true;
static unsigned estimate_writes;
static void (*estimate_store_hook)(void);
static print_estimate_options_t captured_estimate;
print_estimate_options_t print_estimate_options_get(void)
{return (print_estimate_options_t){PRINT_PROGRESS_FILE_RELATIVE,1,1};}
bool print_estimate_options_save(print_estimate_options_t options)
{estimate_writes++;captured_estimate=options;hook(&estimate_store_hook);return estimate_store_ok;}
static void estimate_fixture(void)
{
    assert(!s_estimate_dialog);
    ++s_estimate_epoch;s_estimate_dialog=lv_obj_create(lv_layer_top());estimate_field_own(s_estimate_dialog);
    lv_obj_t **fields[]={&s_estimate_progress,&s_estimate_remaining,&s_estimate_eta};
    for(unsigned i=0;i<3;i++){
        *fields[i]=lv_dropdown_create(s_estimate_dialog);
        lv_dropdown_set_options_static(*fields[i],"Zero\nOne\nTwo\nThree");
        lv_dropdown_set_selected(*fields[i],i+1);estimate_field_own(*fields[i]);
    }
    lv_obj_t *body=lv_obj_create(s_estimate_dialog);
    lv_obj_set_size(body,220,60);
    lv_obj_set_scroll_dir(body,LV_DIR_VER);
    lv_obj_set_pos(lv_obj_create(body),0,150);
    s_estimate_status=lv_label_create(body);lv_obj_set_y(s_estimate_status,110);lv_label_set_text(s_estimate_status,"Retained");estimate_field_own(s_estimate_status);
    s_estimate_save=lv_button_create(s_estimate_dialog);estimate_field_own(s_estimate_save);
    lv_obj_add_event_cb(s_estimate_save,estimate_dialog_save,LV_EVENT_CLICKED,NULL);
}
static void estimate_click(void){lv_obj_send_event(s_estimate_save,LV_EVENT_CLICKED,NULL);}
static void estimate_replace(void){estimate_dialog_close(NULL);estimate_fixture();}
static void estimate_reopen_deleted(lv_event_t *event){(void)event;estimate_fixture();}
static void estimate_safety(void)
{
    estimate_fixture();unsigned before=estimate_writes;
    lv_obj_add_state(s_estimate_save,LV_STATE_DISABLED);estimate_click();assert(estimate_writes==before);
    lv_obj_remove_state(s_estimate_save,LV_STATE_DISABLED);
    estimate_store_ok=false;estimate_click();
    assert(estimate_writes==before+1&&s_estimate_dialog&&strstr(lv_label_get_text(s_estimate_status),"Could not save"));
    lv_obj_t *body=lv_obj_get_parent(s_estimate_status);
    lv_area_t feedback,viewport;
    lv_obj_get_coords(s_estimate_status,&feedback);lv_obj_get_content_coords(body,&viewport);
    assert(lv_obj_get_scroll_y(body)>0&&feedback.y1>=viewport.y1&&feedback.y2<=viewport.y2);
    assert(captured_estimate.progress==1&&captured_estimate.remaining_sources==2&&captured_estimate.eta_sources==3);
    estimate_store_ok=true;estimate_store_hook=estimate_click;estimate_click();
    assert(estimate_writes==before+2&&!s_estimate_dialog);
    for(unsigned i=0;i<3;i++){
        estimate_fixture();
        lv_obj_t *fields[]={s_estimate_progress,s_estimate_remaining,s_estimate_eta};
        before=estimate_writes;lv_obj_delete(fields[i]);estimate_click();
        assert(estimate_writes==before&&lv_obj_has_state(s_estimate_save,LV_STATE_DISABLED));
        estimate_dialog_close(NULL);
    }
    estimate_fixture();lv_obj_delete(s_estimate_status);assert(!s_estimate_status);
    estimate_store_ok=false;estimate_click();assert(s_estimate_dialog);estimate_dialog_close(NULL);
    estimate_fixture();estimate_store_ok=true;estimate_store_hook=estimate_replace;estimate_click();
    assert(s_estimate_dialog&&!strcmp(lv_label_get_text(s_estimate_status),"Retained"));estimate_dialog_close(NULL);
    estimate_fixture();estimate_store_ok=false;estimate_store_hook=estimate_replace;estimate_click();
    assert(s_estimate_dialog&&!strcmp(lv_label_get_text(s_estimate_status),"Retained"));estimate_dialog_close(NULL);
    estimate_fixture();lv_obj_add_event_cb(s_estimate_dialog,estimate_reopen_deleted,LV_EVENT_DELETE,NULL);
    estimate_store_ok=true;estimate_click();assert(s_estimate_dialog);estimate_dialog_close(NULL);
    estimate_fixture();lv_obj_delete(s_estimate_save);assert(!s_estimate_save);estimate_dialog_save(NULL);estimate_dialog_close(NULL);
    assert(!s_estimate_dialog&&!s_estimate_progress&&!s_estimate_remaining&&!s_estimate_eta&&!s_estimate_status&&!s_estimate_save);
}
static void flush(lv_display_t *display,const lv_area_t *area,uint8_t *pixels){(void)area;(void)pixels;lv_display_flush_ready(display);}
static void build_controls(void)
{
    assert(!settings_panel);
    settings_panel=lv_obj_create(lv_screen_active());++s_settings_page_epoch;
    lv_obj_add_event_cb(settings_panel,settings_page_deleted,LV_EVENT_DELETE,NULL);
    s_brightness_slider=lv_slider_create(settings_panel);lv_slider_set_range(s_brightness_slider,10,100);
    lv_slider_set_value(s_brightness_slider,s_display_brightness_percent,LV_ANIM_OFF);
    s_brightness_value=lv_label_create(settings_panel);lv_label_set_text(s_brightness_value,"CURRENT");
    lv_obj_add_event_cb(s_brightness_slider,settings_brightness_changed_cb,LV_EVENT_VALUE_CHANGED,NULL);
    lv_obj_add_event_cb(s_brightness_slider,settings_brightness_save_cb,LV_EVENT_RELEASED,NULL);
    s_brightness_hint=lv_label_create(settings_panel);settings_display_field_own(s_brightness_hint);
    settings_display_field_own(s_brightness_slider);settings_display_field_own(s_brightness_value);
    s_timezone_label=lv_label_create(settings_panel);lv_label_set_text(s_timezone_label,"Old zone");settings_display_field_own(s_timezone_label);
    s_reboot_action=lv_button_create(settings_panel);settings_display_field_own(s_reboot_action);lv_obj_add_event_cb(s_reboot_action,settings_reboot_cb,LV_EVENT_CLICKED,NULL);
    s_sleep_action=lv_obj_create(settings_panel);settings_sleep_label=lv_label_create(s_sleep_action);
    lv_label_set_text(settings_sleep_label,settings_sleep_timeout_text());
    settings_display_field_own(s_sleep_action);settings_display_field_own(settings_sleep_label);
    lv_obj_add_event_cb(s_sleep_action,settings_sleep_card_cb,LV_EVENT_CLICKED,NULL);
}
static void preview(int value){lv_slider_set_value(s_brightness_slider,value,LV_ANIM_OFF);lv_obj_send_event(s_brightness_slider,LV_EVENT_VALUE_CHANGED,NULL);}
static void release(void){lv_obj_send_event(s_brightness_slider,LV_EVENT_RELEASED,NULL);}
static void sleep_tap(void){lv_obj_send_event(s_sleep_action,LV_EVENT_CLICKED,NULL);}
static void replace_page(void){hide_settings_tab();build_controls();}
static void nested_preview(void){preview(20);sleep_tap();assert(!ui_settings_restore_display_preferences(25,30));}
static void nested_save(void){release();sleep_tap();}
static void retire_overlay(void){lv_obj_delete(s_sleep_wake_overlay);}
static void pump(void){lv_tick_inc(20);lv_timer_handler();}
static lv_indev_state_t touch_state=LV_INDEV_STATE_RELEASED;
static unsigned notice_clicks;
static void read_touch(lv_indev_t *input,lv_indev_data_t *data)
{
    (void)input;
    data->point=(lv_point_t){32,32};
    data->state=touch_state;
}
static void notice_clicked(lv_event_t *event){(void)event;notice_clicks++;}
static void wake_over_new_notice(lv_indev_t *input)
{
    settings_enter_display_sleep();
    assert(s_display_sleeping&&hardware_brightness==0);

    /* A printer-offline notice is created after blanking. Its action must
     * not intercept the first tap even when pressed over the button. */
    lv_obj_t *notice=lv_button_create(lv_layer_top());
    lv_obj_set_pos(notice,16,16);
    lv_obj_set_size(notice,96,48);
    lv_obj_add_event_cb(notice,notice_clicked,LV_EVENT_CLICKED,NULL);
    lv_obj_update_layout(notice);
    unsigned clicks=notice_clicks,sets=hardware_sets;
    touch_state=LV_INDEV_STATE_PRESSED;
    lv_indev_read(input);
    assert(!s_display_sleeping&&hardware_brightness==70&&hardware_sets==sets+1);
    pump(); /* The shield is removed while the finger is still down. */
    lv_indev_read(input);
    touch_state=LV_INDEV_STATE_RELEASED;
    lv_indev_read(input);
    assert(notice_clicks==clicks);
    touch_state=LV_INDEV_STATE_PRESSED;
    lv_indev_read(input);
    touch_state=LV_INDEV_STATE_RELEASED;
    lv_indev_read(input);
    assert(notice_clicks==clicks+1);
    lv_obj_delete(notice);
}
int main(void)
{
    lv_init();lv_display_t *display=lv_display_create(1024,600);static uint8_t pixels[1024*20*2];
    lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(display,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(display,flush);
    lv_indev_t *input=lv_indev_create();
    lv_indev_set_type(input,LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(input,read_touch);
    lv_indev_set_mode(input,LV_INDEV_MODE_EVENT);
    reject_sleep_timer=true;stored_sleep=15;ui_settings_module_init();build_controls();
    assert(!s_sleep_timer&&strstr(lv_label_get_text(settings_sleep_label),"Unavailable"));
    unsigned initial_commits=commits;
    sleep_tap();assert(commits==initial_commits&&stored_sleep==15);
    assert(!ui_settings_restore_display_preferences(55,30)&&commits==initial_commits);
    reject_sleep_timer=false;sleep_tap();
    assert(s_sleep_timer&&commits==initial_commits&&!strcmp(lv_label_get_text(settings_sleep_label),"15 MIN"));
    hide_settings_tab();stored_sleep=0;
    ui_settings_module_init();lv_timer_t *timer=s_sleep_timer;ui_settings_module_init();assert(s_sleep_timer==timer&&hardware_brightness==100);
    for(unsigned width=0;width<3;width++){
        lv_display_set_resolution(display,(int[]){1024,640,480}[width],width==2?400:600);
        assert(ui_settings_restore_display_preferences(100,0));build_controls();unsigned reviews=reboot_reviews;lv_obj_add_state(s_reboot_action,LV_STATE_DISABLED);lv_obj_send_event(s_reboot_action,LV_EVENT_CLICKED,NULL);assert(reboot_reviews==reviews);lv_obj_remove_state(s_reboot_action,LV_STATE_DISABLED);lv_obj_send_event(s_reboot_action,LV_EVENT_CLICKED,NULL);assert(reboot_reviews==reviews+1);lv_obj_delete(s_reboot_action);assert(!s_reboot_action);settings_reboot_cb(NULL);assert(reboot_reviews==reviews+1);
        fail_brightness=true;unsigned before=warnings;preview(40);assert(s_display_brightness_percent==100&&hardware_brightness==100&&lv_slider_get_value(s_brightness_slider)==100&&warnings==before+1);fail_brightness=false;
        unsigned sets=hardware_sets;hardware_hook=nested_preview;preview(40);assert(hardware_sets==sets+1&&s_display_brightness_percent==40&&s_sleep_timeout_minutes==0);
        fail_open=true;before=commits;release();assert(commits==before&&s_saved_display_brightness_percent==100);fail_open=false;
        fail_set=true;release();assert(commits==before&&s_saved_display_brightness_percent==100);fail_set=false;
        fail_commit=true;release();assert(s_saved_display_brightness_percent==100&&s_display_brightness_percent==40);assert(strstr(lv_label_get_text(s_brightness_hint),"Not saved"));fail_commit=false;
        before=commits;storage_hook=nested_save;release();assert(commits==before+1&&stored_brightness==40&&s_saved_display_brightness_percent==40);
        assert(!strcmp(lv_label_get_text(s_brightness_hint),"Display backlight level"));
        release();assert(commits==before+1);
        hardware_hook=replace_page;preview(60);assert(s_brightness_value&&!strcmp(lv_label_get_text(s_brightness_value),"CURRENT")&&s_display_brightness_percent==60);
        storage_hook=replace_page;release();assert(stored_brightness==60&&s_saved_display_brightness_percent==60&&!strcmp(lv_label_get_text(s_brightness_value),"CURRENT"));ui_settings_refresh();assert(!strcmp(lv_label_get_text(s_timezone_label),"Central Europe"));assert(lv_slider_get_value(s_brightness_slider)==60&&!strcmp(lv_label_get_text(s_brightness_value),"60%"));
        lv_obj_delete(s_brightness_value);assert(!s_brightness_value);preview(70);release();assert(stored_brightness==70);
        lv_obj_delete(s_brightness_slider);assert(!s_brightness_slider);settings_brightness_changed_cb(NULL);settings_brightness_save_cb(NULL);
        fail_commit=true;before=warnings;sleep_tap();assert(s_sleep_timeout_minutes==0&&stored_sleep==0&&warnings==before+1&&!strcmp(lv_label_get_text(settings_sleep_label),"OFF / Not saved"));fail_commit=false;
        ui_settings_refresh();assert(!strcmp(lv_label_get_text(settings_sleep_label),"OFF / Not saved"));
        sleep_tap();assert(s_sleep_timeout_minutes==5&&stored_sleep==5&&!strcmp(lv_label_get_text(settings_sleep_label),"5 MIN"));
        storage_hook=replace_page;sleep_tap();assert(s_sleep_timeout_minutes==15&&stored_sleep==15&&settings_sleep_label);ui_settings_refresh();assert(!strcmp(lv_label_get_text(settings_sleep_label),"15 MIN"));
        sleep_tap();assert(s_sleep_timeout_minutes==30);sleep_tap();assert(s_sleep_timeout_minutes==0);
        lv_obj_delete(settings_sleep_label);assert(!settings_sleep_label);before=commits;settings_sleep_card_cb(NULL);assert(commits==before);
        lv_obj_delete(settings_panel);assert(!settings_panel&&!s_brightness_slider&&!s_sleep_action&&!s_settings_content);
        assert(ui_settings_restore_display_preferences(70,5));
        before=hardware_offs;settings_sleep_timer_cb(NULL);assert(hardware_offs==before);
        fail_off=true;settings_enter_display_sleep();assert(!s_display_sleeping&&!s_sleep_wake_overlay);fail_off=false;
        lv_display_trigger_activity(display);lv_tick_inc(300000);settings_sleep_timer_cb(s_sleep_timer);assert(s_display_sleeping&&s_sleep_wake_overlay&&hardware_brightness==0);
        fail_brightness=true;lv_obj_send_event(s_sleep_wake_overlay,LV_EVENT_PRESSED,NULL);assert(s_display_sleeping&&s_sleep_wake_overlay&&hardware_brightness==0);fail_brightness=false;
        sets=hardware_sets;lv_obj_send_event(s_sleep_wake_overlay,LV_EVENT_PRESSED,NULL);assert(!s_display_sleeping&&!s_sleep_wake_overlay&&hardware_brightness==70&&hardware_sets==sets+1);settings_wake_display_cb(NULL);assert(hardware_sets==sets+1);pump();
        settings_enter_display_sleep();lv_obj_delete(s_sleep_wake_overlay);assert(!s_display_sleeping&&!s_sleep_wake_overlay&&hardware_brightness==70);
        settings_enter_display_sleep();fail_brightness=true;lv_obj_delete(s_sleep_wake_overlay);assert(s_display_sleeping&&s_sleep_wake_overlay);fail_brightness=false;settings_wake_display_cb(NULL);pump();
        wake_over_new_notice(input);
        hardware_hook=retire_overlay;settings_enter_display_sleep();assert(!s_display_sleeping&&!s_sleep_wake_overlay&&hardware_brightness==70);pump();
        settings_enter_display_sleep();sets=hardware_sets;assert(ui_settings_restore_display_preferences(80,15));assert(s_display_sleeping&&hardware_sets==sets&&hardware_brightness==0);settings_wake_display_cb(NULL);pump();assert(hardware_brightness==80);
        settings_enter_display_sleep();assert(ui_settings_restore_display_preferences(90,0));pump();assert(!s_display_sleeping&&!s_sleep_wake_overlay&&hardware_brightness==90);
        assert(!ui_settings_restore_display_preferences(9,0)&&!ui_settings_restore_display_preferences(100,1));
    }
    estimate_safety();
    lv_timer_delete(s_sleep_timer);s_sleep_timer=NULL;lv_display_delete(display);lv_deinit();
    puts("PASS: real Settings brightness/sleep callbacks, captured persistence, SDK/NVS faults, retry, nested dispatch, page/field replacement, owned timer, wake above new notices (including held touch), wake failure shield, external overlay deletion and restored sleep preferences at three viewports plus estimate-dialog field retirement, save retries, duplicate actions and replacement-safe completion");
}
