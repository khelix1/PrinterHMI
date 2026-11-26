#if defined(PRINTERHMI_DEMO_RUNTIME) || defined(PRINTERHMI_DEMO_UI)
#include "demo_mode.h"
#endif
#include "ui_settings.h"
#include "firmware_identity.h"
#include "ui_scroll_anchor.h"
#include "ui_text.h"
#include "ui_toast.h"
#include "ui_global_estop.h"
#include "ui_page_layout_profile.h"
#include "ui_settings_popups.h"
#include "ui_settings_components.h"
#include "ui_settings_backup_popup.h"
#include "ui_event_history_popup.h"
#include "ui_about_popup.h"
#include "settings_system_info.h"
#include "timezone_config.h"
#include "theme_manager.h"
#include "ui_appearance_popups.h"
#include "ui_value_update.h"
#include "ui_form_dialog.h"
#include "ui_selector_style.h"
#include "print_estimates.h"

#include "bsp/display.h"
#include "esp_err.h"
#include "nvs.h"


#include "ui_theme.h"
#include "ui_page_geometry.h"
#include "ui_page_title.h"
#include "ui_widgets.h"
#include "ui_studio_layout.h"
#include "ui_shell.h"

static const char *TAG = "ui_settings";

#include "esp_log.h"
#include "esp_system.h"
#include "esp_app_desc.h"

#include <stdio.h>

static int s_display_brightness_percent = 100;
static int s_saved_display_brightness_percent = 100;

#define SETTINGS_NVS_NAMESPACE "display"
#define SETTINGS_NVS_BRIGHTNESS_KEY "brightness"
#define SETTINGS_NVS_SLEEP_KEY "sleep_min"

static uint8_t s_sleep_timeout_minutes = 0;
static bool s_sleep_save_failed;
static lv_timer_t *s_sleep_timer = NULL;
static lv_obj_t *s_sleep_wake_overlay = NULL;
static bool s_display_sleeping = false;
static lv_obj_t *s_timezone_label = NULL;
static lv_obj_t *s_theme_label = NULL;
static lv_obj_t *s_notifications_label;
static ui_settings_theme_rebuild_cb_t s_theme_rebuild_cb = NULL;
static lv_obj_t *s_settings_content;
static lv_obj_t *s_brightness_hint;
static bool s_brightness_save_failed;
static lv_obj_t *s_brightness_slider,*s_brightness_value,*s_sleep_action,*s_reboot_action;
static uint32_t s_settings_page_epoch;
static bool s_display_io_dispatching,s_wake_pending;
#ifdef PRINTERHMI_DEMO_UI
static void settings_demo_cb(lv_event_t *event)
{ (void)event; ui_demo_mode_show(); }
#endif
static lv_obj_t *s_estimate_dialog, *s_estimate_progress, *s_estimate_remaining, *s_estimate_eta, *s_estimate_status, *s_estimate_save;
static uint32_t s_estimate_epoch;
static bool s_estimate_saving;

static void estimate_dialog_retire(void)
{
    ++s_estimate_epoch;
    s_estimate_dialog = s_estimate_progress = s_estimate_remaining = s_estimate_eta = s_estimate_status = s_estimate_save = NULL;
}
static void estimate_dialog_deleted(lv_event_t *event)
{
    lv_obj_t *target = lv_event_get_target_obj(event);
    if (target == s_estimate_dialog) { estimate_dialog_retire(); return; }
    lv_obj_t **fields[] = {&s_estimate_progress, &s_estimate_remaining, &s_estimate_eta, &s_estimate_status, &s_estimate_save};
    for (unsigned i = 0; i < sizeof(fields)/sizeof(fields[0]); ++i)
        if (*fields[i] == target) *fields[i] = NULL;
    if (s_estimate_dialog && (!s_estimate_progress || !s_estimate_remaining || !s_estimate_eta)) {
        if (s_estimate_save) lv_obj_add_state(s_estimate_save, LV_STATE_DISABLED);
        if (s_estimate_status) lv_label_set_text(s_estimate_status, "Fields unavailable. Close and reopen this dialog.");
    }
}
static void estimate_field_own(lv_obj_t *field)
{
    if (field) lv_obj_add_event_cb(field, estimate_dialog_deleted, LV_EVENT_DELETE, NULL);
}
static void estimate_dialog_close(lv_event_t *event)
{
    (void)event;
    lv_obj_t *dialog = s_estimate_dialog;
    estimate_dialog_retire();
    if (dialog) lv_obj_delete(dialog);
}
static void estimate_dialog_save(lv_event_t *event)
{
    if (!s_estimate_dialog || s_estimate_saving || !s_estimate_save ||
        !s_estimate_progress || !s_estimate_remaining || !s_estimate_eta ||
        !event || lv_event_get_code(event) != LV_EVENT_CLICKED ||
        lv_event_get_target_obj(event) != s_estimate_save ||
        lv_event_get_current_target_obj(event) != s_estimate_save ||
        lv_obj_has_state(s_estimate_save, LV_STATE_DISABLED)) return;
    uint32_t epoch = s_estimate_epoch;
    print_estimate_options_t options = {
        lv_dropdown_get_selected(s_estimate_progress),
        lv_dropdown_get_selected(s_estimate_remaining),
        lv_dropdown_get_selected(s_estimate_eta),
    };
    s_estimate_saving = true;
    bool saved = print_estimate_options_save(options);
    s_estimate_saving = false;
    if (epoch != s_estimate_epoch || !s_estimate_dialog) return;
    if (saved) estimate_dialog_close(NULL);
    else ui_value_reveal_text(s_estimate_status, "Could not save. Try again.");
}

static lv_obj_t *estimate_dropdown(lv_obj_t *body, const char *label, const char *options, unsigned selected)
{
    ui_form_text(body, label, UI_FONT_BODY, UI_TEXT);
    lv_obj_t *dropdown = lv_dropdown_create(body);
    lv_dropdown_set_options_static(dropdown, options);
    lv_dropdown_set_selected(dropdown, selected);
    lv_obj_set_width(dropdown, LV_PCT(100));
    ui_selector_style(dropdown, UI_FONT_BODY);
    estimate_field_own(dropdown);
    return dropdown;
}

static void settings_print_estimate_cb(lv_event_t *event)
{
    (void)event;
    if (s_estimate_dialog || s_estimate_saving) return;
    lv_obj_t *dialog = ui_form_dialog("Print progress & time", 610, 490, UI_POPUP_STANDARD);
    if (!dialog) return;
    ++s_estimate_epoch;
    s_estimate_dialog = dialog;
    estimate_field_own(dialog);
    ui_form_divide_title(dialog);
    lv_obj_t *body = ui_form_body(dialog);
    print_estimate_options_t options = print_estimate_options_get();
    static const char sources[] =
        "Off\nFile\nFilament\nFile + Filament\nSlicer\nFile + Slicer\nFilament + Slicer\nFile + Filament + Slicer";
    s_estimate_progress = estimate_dropdown(body, "Print progress",
        "File position (relative)\nFile position (absolute)\nSlicer (M73)\nFilament", options.progress);
    s_estimate_remaining = estimate_dropdown(body, "Estimated time remaining", sources, options.remaining_sources);
    s_estimate_eta = estimate_dropdown(body, "ETA (finish time)", sources, options.eta_sources);
    s_estimate_status = ui_form_text(body,
        "Available sources are averaged. A missing source is skipped.", UI_FONT_BODY, UI_TEXT_DIM);
    ui_form_action(dialog, UI_BUTTON_SECONDARY, "Cancel", estimate_dialog_close, NULL);
    estimate_field_own(s_estimate_status);
    s_estimate_save = ui_form_action(dialog, UI_BUTTON_PRIMARY, "Save", estimate_dialog_save, NULL);
    estimate_field_own(s_estimate_save);
    ui_form_finish(dialog);
}
static void settings_display_field_deleted(lv_event_t *event)
{
    lv_obj_t *target=lv_event_get_target_obj(event);
    lv_obj_t **fields[]={&s_brightness_slider,&s_brightness_value,&s_brightness_hint,&s_sleep_action,&settings_sleep_label,&s_timezone_label,&s_theme_label,&s_notifications_label,&s_settings_content,&s_reboot_action};
    for(size_t i=0;i<sizeof(fields)/sizeof(fields[0]);i++)if(*fields[i]==target)*fields[i]=NULL;
}
static void settings_display_field_own(lv_obj_t *field)
{if(field)lv_obj_add_event_cb(field,settings_display_field_deleted,LV_EVENT_DELETE,NULL);}
static void settings_page_retire(void)
{
    ++s_settings_page_epoch;
    settings_panel=s_settings_content=s_brightness_slider=s_brightness_value=s_brightness_hint=s_sleep_action=s_reboot_action=NULL;
    settings_sleep_label=s_timezone_label=s_theme_label=s_notifications_label=NULL;
    s_theme_rebuild_cb=NULL;
    settings_system_info_unbind();
    estimate_dialog_close(NULL);
    ui_toast_preferences_close();ui_appearance_popups_close_all();ui_settings_popups_close_all();ui_settings_backup_popup_close();ui_about_popup_close();
}
static void settings_page_deleted(lv_event_t *event)
{if(lv_event_get_target_obj(event)==settings_panel)settings_page_retire();}
static bool settings_brightness_event(lv_event_t *event,lv_event_code_t code)
{
    return event && settings_panel && s_brightness_slider && lv_event_get_code(event)==code &&
        lv_event_get_target_obj(event)==s_brightness_slider && !s_display_io_dispatching &&
        !lv_obj_has_state(s_brightness_slider,LV_STATE_DISABLED) && !s_display_sleeping;
}
static void settings_rebuild_preserving_scroll(void)
{
    if(!s_theme_rebuild_cb)return;
    ui_scroll_anchor_t saved=ui_scroll_anchor_capture(s_settings_content);
    s_theme_rebuild_cb();
    ui_scroll_anchor_restore(s_settings_content,saved);
}

static void settings_timezone_changed(void)
{
    if (s_timezone_label) {
        lv_label_set_text(
            s_timezone_label,
            timezone_config_selected_label());
    }

    ui_shell_refresh_clock();
}

static void settings_timezone_card_cb(lv_event_t *event)
{
    (void)event;
    ui_settings_popups_show_timezone(settings_timezone_changed);
}

static void settings_theme_changed(void)
{
    if (s_theme_label) {
        lv_label_set_text(
            s_theme_label,
            theme_manager_active_label());
    }

    if (s_theme_rebuild_cb) {
        settings_rebuild_preserving_scroll();
    }
}

static void settings_theme_card_cb(lv_event_t *event)
{
    (void)event;
    ui_settings_popups_show_theme(settings_theme_changed);
}

static void settings_appearance_changed(void)
{
    settings_rebuild_preserving_scroll();
}

static void settings_accent_card_cb(lv_event_t *event)
{
    (void)event;
    ui_appearance_popups_show_accent(settings_appearance_changed);
}

static void settings_density_card_cb(lv_event_t *event)
{
    (void)event;
    ui_appearance_popups_show_density(settings_appearance_changed);
}

static void settings_accessibility_card_cb(lv_event_t *event)
{
    (void)event;
    ui_appearance_popups_show_accessibility(settings_appearance_changed);
}

static void settings_notifications_changed(void)
{
    if (s_notifications_label) lv_label_set_text(s_notifications_label,ui_toast_preference_label());
}
static void settings_notifications_cb(lv_event_t *event)
{
    (void)event; ui_toast_preferences_show(settings_notifications_changed);
}

static void settings_event_history_cb(lv_event_t *event)
{
    (void)event;
    ui_event_history_popup_show();
}


static void settings_about_cb(lv_event_t *event)
{
    (void)event;
    ui_about_popup_show();
}


static void settings_backup_cb(lv_event_t *event)
{
#ifdef PRINTERHMI_DEMO_RUNTIME
    if(demo_mode_enabled()){ui_toast_show(UI_STATUS_WARNING,"Offline demo","Exit demo before opening configuration backups.");return;}
#endif
    (void)event;
    ui_settings_backup_popup_show();
}

static void settings_refresh_brightness_hint(void)
{
    bool unsaved = s_brightness_save_failed &&
        s_display_brightness_percent != s_saved_display_brightness_percent;
    ui_value_set_text(s_brightness_hint, unsaved ?
        "Not saved. Adjust to retry." : "Display backlight level");
}

static void settings_brightness_changed_cb(lv_event_t *e)
{
    if(!settings_brightness_event(e,LV_EVENT_VALUE_CHANGED))return;
    int requested=lv_slider_get_value(s_brightness_slider);
    if(requested<10 || requested>100)return;
    uint32_t epoch=s_settings_page_epoch;
    s_display_io_dispatching=true;
    esp_err_t error=bsp_display_brightness_set(requested);
    if(error==ESP_OK)s_display_brightness_percent=requested;
    if(epoch==s_settings_page_epoch && s_brightness_slider){
        if(error!=ESP_OK)lv_slider_set_value(s_brightness_slider,s_display_brightness_percent,LV_ANIM_OFF);
        char value[16];snprintf(value,sizeof(value),"%d%%",s_display_brightness_percent);
        ui_value_set_text(s_brightness_value,value);
        settings_refresh_brightness_hint();
        if(error!=ESP_OK)ui_toast_show(UI_STATUS_WARNING,"BRIGHTNESS NOT APPLIED","The previous brightness is retained. Try the slider again.");
    }
    s_display_io_dispatching=false;
}


static void settings_brightness_save_cb(lv_event_t *e)
{
    if(!settings_brightness_event(e,LV_EVENT_RELEASED))return;
    int requested=s_display_brightness_percent;
    if(requested==s_saved_display_brightness_percent)return;
    uint32_t epoch=s_settings_page_epoch;
    s_display_io_dispatching=true;
    nvs_handle_t handle;
    esp_err_t error=nvs_open(SETTINGS_NVS_NAMESPACE,NVS_READWRITE,&handle);
    if(error==ESP_OK){
        error=nvs_set_u8(handle,SETTINGS_NVS_BRIGHTNESS_KEY,(uint8_t)requested);
        if(error==ESP_OK)error=nvs_commit(handle);
        nvs_close(handle);
    }
    s_brightness_save_failed = error != ESP_OK;
    if(error==ESP_OK)s_saved_display_brightness_percent=requested;
    if(epoch==s_settings_page_epoch) {
        settings_refresh_brightness_hint();
        if(error!=ESP_OK)ui_toast_show(UI_STATUS_WARNING,"BRIGHTNESS NOT SAVED",
            "Brightness changed for now. Adjust it again to retry saving.");
    }
    s_display_io_dispatching=false;
}


static const char *settings_sleep_timeout_text(void)
{
    if(s_sleep_timeout_minutes && !s_sleep_timer)return "Unavailable / Tap to retry";
    switch (s_sleep_timeout_minutes) {
        case 5:
            return s_sleep_save_failed ? "5 MIN / Not saved" : "5 MIN";

        case 15:
            return s_sleep_save_failed ? "15 MIN / Not saved" : "15 MIN";

        case 30:
            return s_sleep_save_failed ? "30 MIN / Not saved" : "30 MIN";

        case 0:
        default:
            return s_sleep_save_failed ? "OFF / Not saved" : "OFF";
    }
}


static void settings_wake_display_cb(lv_event_t *event);
static bool settings_create_wake_overlay(void);
static void settings_wake_overlay_deleted(lv_event_t *event)
{
    if(lv_event_get_target_obj(event)!=s_sleep_wake_overlay)return;
    s_sleep_wake_overlay=NULL;
    if(s_display_sleeping){
        s_wake_pending=true;
        if(!s_display_io_dispatching)settings_wake_display_cb(NULL);
    }
}
static bool settings_create_wake_overlay(void)
{
    if(s_sleep_wake_overlay)return true;
    /* Notices can appear while blanked. Keep the wake shield above the
     * application layer so a new notice cannot take the first touch. */
    lv_obj_t *layer=lv_layer_sys();
    if(!layer)return false;
    s_sleep_wake_overlay=lv_obj_create(layer);
    if(!s_sleep_wake_overlay)return false;
    lv_obj_set_size(s_sleep_wake_overlay,LV_PCT(100),LV_PCT(100));
    lv_obj_set_pos(s_sleep_wake_overlay,0,0);
    lv_obj_clear_flag(s_sleep_wake_overlay,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_sleep_wake_overlay,LV_OBJ_FLAG_CLICKABLE);
    ui_apply_surface_role(s_sleep_wake_overlay,UI_SURFACE_TRANSPARENT);
    lv_obj_add_event_cb(s_sleep_wake_overlay,settings_wake_display_cb,LV_EVENT_PRESSED,NULL);
    lv_obj_add_event_cb(s_sleep_wake_overlay,settings_wake_overlay_deleted,LV_EVENT_DELETE,NULL);
    lv_obj_move_foreground(s_sleep_wake_overlay);
    lv_obj_update_layout(s_sleep_wake_overlay);
    return true;
}
static void settings_wake_display_cb(lv_event_t *event)
{
    if(!s_display_sleeping || s_display_io_dispatching ||
        (event && (lv_event_get_code(event)!=LV_EVENT_PRESSED || lv_event_get_target_obj(event)!=s_sleep_wake_overlay)))return;
    s_display_io_dispatching=true;s_wake_pending=false;
    esp_err_t error=bsp_display_brightness_set(s_display_brightness_percent);
    if(error!=ESP_OK){
        /* Keep the first-touch shield for another wake attempt. */
        (void)settings_create_wake_overlay();
        s_wake_pending=false;s_display_io_dispatching=false;
        ESP_LOGE(TAG,"Display wake failed: %s",esp_err_to_name(error));
        return;
    }
    s_display_sleeping=false;s_wake_pending=false;
    lv_display_trigger_activity(lv_display_get_default());
    lv_indev_t *input=event ? lv_event_get_indev(event) : NULL;
    if(input)lv_indev_wait_release(input);
    lv_obj_t *overlay=s_sleep_wake_overlay;s_sleep_wake_overlay=NULL;
    if(overlay)lv_obj_delete_async(overlay);
    s_display_io_dispatching=false;
}
static void settings_enter_display_sleep(void)
{
    if(s_display_sleeping || !s_sleep_timeout_minutes || s_display_io_dispatching || !settings_create_wake_overlay())return;
    s_display_io_dispatching=true;s_display_sleeping=true;
    esp_err_t error=bsp_display_backlight_off();
    if(error!=ESP_OK){
        s_display_sleeping=false;s_wake_pending=false;
        lv_obj_t *overlay=s_sleep_wake_overlay;s_sleep_wake_overlay=NULL;
        if(overlay)lv_obj_delete(overlay);
        ESP_LOGE(TAG,"Display sleep failed: %s",esp_err_to_name(error));
    }
    s_display_io_dispatching=false;
    if(s_wake_pending && s_display_sleeping)settings_wake_display_cb(NULL);
}
static void settings_sleep_timer_cb(lv_timer_t *timer)
{
    if(timer!=s_sleep_timer || !s_sleep_timer || s_display_sleeping || !s_sleep_timeout_minutes || s_display_io_dispatching)return;
    lv_display_t *display=lv_display_get_default();
    if(display && lv_display_get_inactive_time(display)>=(uint32_t)s_sleep_timeout_minutes*60U*1000U)settings_enter_display_sleep();
}
static bool settings_ensure_sleep_timer(void)
{
    if (!s_sleep_timer) s_sleep_timer=lv_timer_create(settings_sleep_timer_cb,1000,NULL);
    return s_sleep_timer!=NULL;
}
static bool settings_save_sleep_timeout(uint8_t requested)
{
    nvs_handle_t handle;
    esp_err_t error=nvs_open(SETTINGS_NVS_NAMESPACE,NVS_READWRITE,&handle);
    if(error!=ESP_OK)return false;
    error=nvs_set_u8(handle,SETTINGS_NVS_SLEEP_KEY,requested);
    if(error==ESP_OK)error=nvs_commit(handle);
    nvs_close(handle);
    return error==ESP_OK;
}

void ui_settings_module_init(void)
{
    uint8_t saved_brightness = 100;
    uint8_t saved_sleep_timeout = 0;
    nvs_handle_t handle;

    esp_err_t open_err =
        nvs_open(
            SETTINGS_NVS_NAMESPACE,
            NVS_READONLY,
            &handle);

    esp_err_t brightness_err = open_err;
    esp_err_t sleep_err = open_err;

    if (open_err == ESP_OK) {
        brightness_err =
            nvs_get_u8(
                handle,
                SETTINGS_NVS_BRIGHTNESS_KEY,
                &saved_brightness);

        sleep_err =
            nvs_get_u8(
                handle,
                SETTINGS_NVS_SLEEP_KEY,
                &saved_sleep_timeout);

        nvs_close(handle);
    }

    if (brightness_err == ESP_OK &&
        saved_brightness >= 10 &&
        saved_brightness <= 100) {
        s_display_brightness_percent =
            saved_brightness;

        s_saved_display_brightness_percent =
            saved_brightness;

        ESP_LOGI(
            TAG,
            "Loaded display brightness: %d%%",
            s_display_brightness_percent);
    } else {
        s_display_brightness_percent = 100;
        s_saved_display_brightness_percent = 100;

        if (brightness_err != ESP_ERR_NVS_NOT_FOUND) {
            ESP_LOGW(
                TAG,
                "Using default display brightness: %s",
                esp_err_to_name(brightness_err));
        }
    }

    if (sleep_err == ESP_OK &&
        (saved_sleep_timeout == 0 ||
         saved_sleep_timeout == 5 ||
         saved_sleep_timeout == 15 ||
         saved_sleep_timeout == 30)) {
        s_sleep_timeout_minutes =
            saved_sleep_timeout;
    } else {
        s_sleep_timeout_minutes = 0;

        if (sleep_err != ESP_ERR_NVS_NOT_FOUND) {
            ESP_LOGW(
                TAG,
                "Using default sleep timeout: %s",
                esp_err_to_name(sleep_err));
        }
    }

    esp_err_t err =
        bsp_display_brightness_set(
            s_display_brightness_percent);

    if (err != ESP_OK) {
        ESP_LOGE(
            TAG,
            "Initial brightness update failed: %s",
            esp_err_to_name(err));
    }

    settings_ensure_sleep_timer();

    ESP_LOGI(
        TAG,
        "Loaded sleep timeout: %s",
        settings_sleep_timeout_text());
}

static lv_obj_t *settings_make_label(
    lv_obj_t *parent,
    const char *text,
    const lv_font_t *font,
    lv_color_t color)
{
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(label, text ? text : ui_text("--"));
    ui_apply_custom_label_style(label, font, color);

    return label;
}

static void settings_klipper_restart_cb(lv_event_t *e);
void ui_settings_show_page(
    const char *sd_card_text,
    const char *storage_text,
    lv_event_cb_t ota_cb,
    lv_event_cb_t network_cb,
    lv_event_cb_t setup_cb,
    ui_settings_theme_rebuild_cb_t theme_rebuild_cb)
{
    s_theme_rebuild_cb = theme_rebuild_cb;

    const ui_settings_layout_profile_t *layout =
        &ui_page_layout_profile_current()->settings;

    if (settings_panel) {
        lv_obj_move_foreground(settings_panel);
        return;
    }

    /*
     * esp_app_desc_t describes the OTA image that is currently running.
     * This avoids stale manually maintained firmware/build strings.
     */
    const esp_app_desc_t *app =
        esp_app_get_description();

    const char *firmware_version =
        app && app->version[0]
            ? app->version
            : "--";

    firmware_identity_t identity;
    firmware_identity_get(&identity);
    char source_revision[40];
    snprintf(source_revision, sizeof(source_revision), "%s%s", identity.revision,
             identity.modified ? " (modified)" : "");

    char image_build[48];

    if (app && app->date[0] && app->time[0]) {
        snprintf(
            image_build,
            sizeof(image_build),
            "%.*s  %.*s",
            (int)sizeof(app->date) - 1, app->date,
            (int)sizeof(app->time) - 1, app->time);
    } else {
        snprintf(
            image_build,
            sizeof(image_build),
            "--");
    }

    settings_panel = lv_obj_create(lv_screen_active());
    ++s_settings_page_epoch;
    lv_obj_add_event_cb(settings_panel,settings_page_deleted,LV_EVENT_DELETE,NULL);

    lv_obj_set_size(settings_panel,
                    UI_PAGE_ROOT_WIDTH,
                    UI_PAGE_ROOT_HEIGHT);
    lv_obj_set_pos(settings_panel,
                   UI_PAGE_ROOT_X,
                   UI_PAGE_ROOT_Y);
    lv_obj_clear_flag(settings_panel, LV_OBJ_FLAG_SCROLLABLE);

    ui_apply_surface_role(settings_panel, UI_SURFACE_PAGE_DEEP);

    /*
     * Operator banner
     */
    lv_obj_t *banner = lv_obj_create(settings_panel);

    lv_obj_set_size(
        banner,
        layout->banner.width,
        layout->banner.height);
    lv_obj_set_pos(
        banner,
        layout->banner.x,
        layout->banner.y);
    lv_obj_clear_flag(banner, LV_OBJ_FLAG_SCROLLABLE);

    ui_apply_surface_role(banner, UI_SURFACE_SECTION);

    lv_obj_t *banner_title = settings_make_label(
        banner,
        "Settings",
        &lv_font_montserrat_16,
        UI_TEXT_BRIGHT);

    lv_obj_set_pos(banner_title, 20, 17);

    lv_obj_t *banner_subtitle = settings_make_label(
        banner,
        layout->subtitle,
        &lv_font_montserrat_14,
        UI_TEXT_DIM);

    lv_obj_set_pos(banner_subtitle, 20, 48);

    lv_obj_t *status = lv_obj_create(banner);

    lv_obj_set_size(status, 142, 34);
    lv_obj_align(status, LV_ALIGN_RIGHT_MID, -18, 0);
    lv_obj_clear_flag(status, LV_OBJ_FLAG_SCROLLABLE);

    ui_apply_surface_role(status, UI_SURFACE_STATUS_PILL);

    lv_obj_t *status_label = settings_make_label(
        status,
        "System ready",
        &lv_font_montserrat_14,
        UI_TEXT_BRIGHT);

    lv_obj_center(status_label);

    /*
     * Scrollable Settings body
     */
    lv_obj_t *content = lv_obj_create(settings_panel);
    settings_display_field_own(content);
    s_settings_content = content;

    lv_obj_set_size(
        content,
        layout->content.width,
        layout->content.height);
    lv_obj_set_pos(
        content,
        layout->content.x,
        layout->content.y);

    lv_obj_set_scroll_dir(content, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_OFF);

    ui_apply_surface_role(content, UI_SURFACE_TRANSPARENT);
    /*
     * Sections align exactly with the shared 800px content rail.
     */
    lv_obj_set_style_pad_left(content, 0, 0);
    lv_obj_set_style_pad_right(content, 0, 0);
    lv_obj_set_style_pad_top(content, 0, 0);
    lv_obj_set_style_pad_bottom(content, 20, 0);

    if(ui_theme_is_studio()) {
        lv_obj_set_pos(content,0,66);lv_obj_set_size(content,976,358);
        lv_obj_set_pos(banner,0,0);lv_obj_set_size(banner,976,62);
        lv_obj_set_style_bg_opa(banner,LV_OPA_TRANSP,0);lv_obj_set_style_border_width(banner,0,0);
        lv_obj_set_pos(banner_title,0,0);ui_apply_custom_label_style(banner_title,UI_FONT_TITLE,UI_TEXT);
        lv_obj_add_flag(banner_subtitle,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(status,LV_OBJ_FLAG_HIDDEN);
    }

    const int row_height = UI_SETTINGS_ROW_HEIGHT;
    const int action_height = UI_SETTINGS_ACTION_HEIGHT;
    const int section_gap = ui_theme_density_metric(10, 14, 18);
    const int first_row_y = 48;
    int section_y = 0;

    /* Setup Center */
    const int setup_height = first_row_y + action_height + 6
#ifdef PRINTERHMI_DEMO_UI
        + action_height + 1
#endif
        ;
    lv_obj_t *setup = ui_settings_section_create(
        content,
        "Setup center",
        section_y,
        setup_height);
    ui_settings_section_add_action_row(
        setup,
        "Run system setup again",
        "Guided Wi-Fi, printer, and camera configuration",
        "Open setup",
        first_row_y,
        setup_cb,
        false);
#ifdef PRINTERHMI_DEMO_UI
    ui_settings_section_add_divider(setup, first_row_y + action_height);
    ui_settings_section_add_action_row(setup, "Offline demo",
        "Explore PrinterHMI using sample printers and data", "Demo",
        first_row_y + action_height + 1, settings_demo_cb, false);
#endif
    section_y += setup_height + section_gap;

    /*
     * Connections
     */
    const int connections_height =
        first_row_y + action_height + 6;

    lv_obj_t *connections = ui_settings_section_create(
        content,
        "Connections",
        section_y,
        connections_height);

    ui_settings_section_add_action_row(
        connections,
        "Network & Moonraker",
        "Wi-Fi, active printer connection and discovery settings",
        "Open network",
        first_row_y,
        network_cb,
        false);

    section_y += connections_height + section_gap;

    /*
     * Firmware and updates
     */
    const int firmware_row_1 = first_row_y;
    const int firmware_row_2 = firmware_row_1 + row_height + 1;
    const int firmware_row_3 = firmware_row_2 + row_height + 1;
    const int firmware_row_4 = firmware_row_3 + row_height + 1;
    const int firmware_row_5 = firmware_row_4 + row_height + 1;
    const int firmware_height = firmware_row_5 + action_height + 6;
    lv_obj_t *firmware = ui_settings_section_create(
        content,
        "Firmware & updates",
        section_y,
        firmware_height);

    ui_settings_section_add_row(
        firmware,
        "Firmware version",
        "Version embedded in the running OTA image",
        firmware_version,
        firmware_row_1,
        NULL);

    ui_settings_section_add_divider(
        firmware, firmware_row_1 + row_height);

    ui_settings_section_add_row(
        firmware,
        "Image build",
        "Compilation date and time of the running image",
        image_build,
        firmware_row_2,
        NULL);

    ui_settings_section_add_divider(
        firmware, firmware_row_2 + row_height);

    ui_settings_section_add_row(
        firmware, "Firmware channel", "Build channel of the running image",
        firmware_identity_channel_name(identity.channel), firmware_row_3, NULL);
    ui_settings_section_add_divider(firmware, firmware_row_3 + row_height);
    ui_settings_section_add_row(
        firmware, "Source revision", "Source commit used to build this image",
        source_revision, firmware_row_4, NULL);
    ui_settings_section_add_divider(firmware, firmware_row_4 + row_height);

    ui_settings_section_add_action_row(
        firmware,
        "Firmware update",
        "Check for and install an OTA update",
        "OTA update",
        firmware_row_5,
        ota_cb,
        false);

    section_y += firmware_height + section_gap;

    /*
     * Device
     */
    const int device_row_1 = first_row_y;
    const int device_row_2 = device_row_1 + action_height + 1;
    const int device_row_3 = device_row_2 + action_height + 1;
    const int device_height = device_row_3 + action_height + 6;
    lv_obj_t *device = ui_settings_section_create(
        content,
        "Maintenance",
        section_y,
        device_height);

    s_reboot_action=ui_settings_section_add_action_row(
        device,
        "Reboot controller",
        "Restart the ESP32-P4 controller",
        "Reboot",
        device_row_1,
        settings_reboot_cb,
        false);

    settings_display_field_own(s_reboot_action);
    ui_settings_section_add_divider(
        device, device_row_1 + action_height);

    ui_settings_section_add_action_row(
        device,
        "Restart Klipper",
        "Restart the active printer firmware",
        "Restart Klipper",
        device_row_2,
        settings_klipper_restart_cb,
        true);

    ui_settings_section_add_divider(
        device, device_row_2 + action_height);

    ui_settings_section_add_action_row(
        device,
        "Factory reset",
        "Erase saved connections and preferences",
        "Factory reset",
        device_row_3,
        reset_settings_cb,
        true);

    section_y += device_height + section_gap;

    /*
     * Time and region
     */
    const int estimate_row_y = first_row_y + row_height + 1;
    const int time_height = estimate_row_y + row_height + 6;
    lv_obj_t *time_region = ui_settings_section_create(
        content,
        "Time & region",
        section_y,
        time_height);

    s_timezone_label = ui_settings_section_add_row(
        time_region,
        "Time zone",
        "Tap to change local time and daylight-saving rules",
        timezone_config_selected_label(),
        first_row_y,
        settings_timezone_card_cb);

    ui_settings_section_add_divider(time_region, estimate_row_y - 1);
    ui_settings_section_add_action_row(time_region, "Print progress & time",
        "Choose sources for progress, time remaining, and ETA", "Configure",
        estimate_row_y, settings_print_estimate_cb, false);

    section_y += time_height + section_gap;

    /*
     * System information
     */
    const int system_row_1 = first_row_y;
    const int system_row_2 = system_row_1 + row_height + 1;
    const int system_row_3 = system_row_2 + row_height + 1;
    const int system_row_4 = system_row_3 + row_height + 1;
    const int system_height = system_row_4 + row_height + 6;
    lv_obj_t *system = ui_settings_section_create(
        content,
        "System information",
        section_y,
        system_height);

    settings_system_info_bind_uptime_label(
        ui_settings_section_add_row(system,"Uptime","Time since controller startup","--",system_row_1,NULL));
    ui_settings_section_add_divider(system,system_row_1+row_height);

    static const char *const heap_captions[]={"Free now","Lowest","Largest block"};
    lv_obj_t *heap_values[3];
    ui_settings_section_add_metrics_row(system,"Internal RAM","Lowest free since startup",
        heap_captions,3,system_row_2,heap_values);
    settings_system_info_bind_heap_metrics(heap_values[0],heap_values[1],heap_values[2]);
    ui_settings_section_add_divider(system,system_row_2+row_height);

    static const char *const psram_captions[]={"Free now","Lowest"};
    lv_obj_t *psram_values[2];
    ui_settings_section_add_metrics_row(system,"PSRAM","Lowest free since startup",
        psram_captions,2,system_row_3,psram_values);
    settings_system_info_bind_psram_metrics(psram_values[0],psram_values[1]);
    ui_settings_section_add_divider(system,system_row_3+row_height);

    settings_system_info_bind_idf_label(
        ui_settings_section_add_row(system,"ESP-IDF version","Framework used to build the running image",
            app && app->idf_ver[0] ? app->idf_ver : settings_system_info_idf_version(),system_row_4,NULL));
    section_y += system_height + section_gap;

    /*
     * Storage
     */
    const int storage_row_1 = first_row_y;
    const int storage_row_2 = storage_row_1 + row_height + 1;
    const int storage_row_3 = storage_row_2 + row_height + 1;
    const int storage_height =
        storage_row_3 + action_height + 6;
    lv_obj_t *storage = ui_settings_section_create(
        content,
        "Storage & backup",
        section_y,
        storage_height);

    ui_settings_section_add_row(
        storage,
        "SD Card",
        "Removable storage status",
        sd_card_text ? sd_card_text : "--",
        storage_row_1,
        NULL);

    ui_settings_section_add_divider(
        storage, storage_row_1 + row_height);

    ui_settings_section_add_row(
        storage,
        "Storage capacity",
        NULL,
        storage_text ? storage_text : "--",
        storage_row_2,
        NULL);

    ui_settings_section_add_divider(
        storage,
        storage_row_2 + row_height);

    ui_settings_section_add_action_row(
        storage,
        "Configuration backup",
        "Back up or restore profiles and interface settings",
        "Backup / restore",
        storage_row_3,
        settings_backup_cb,
        false);

    section_y += storage_height + section_gap;

    /*
     * Operator history
     */
    const int operator_height =
        first_row_y + row_height + 1 + action_height + 6;

    lv_obj_t *operator_section =
        ui_settings_section_create(
            content,
            "Notifications & history",
            section_y,
            operator_height);

    s_notifications_label = ui_settings_section_add_row(operator_section,
        "Notifications", "System-wide level; faults remain visible",
        ui_toast_preference_label(), first_row_y, settings_notifications_cb);

    ui_settings_section_add_divider(operator_section,first_row_y+row_height);

    ui_settings_section_add_action_row(
        operator_section,
        "Event history",
        "Recent connection, firmware, and machine events",
        "View history",
        first_row_y + row_height + 1,
        settings_event_history_cb,
        false);

    section_y += operator_height + section_gap;

    /*
     * Display
     */
    const int display_row_1 = first_row_y;
    const int display_row_2 = display_row_1 + row_height + 1;
    const int display_row_3 = display_row_2 + row_height + 1;
    const int display_row_4 = display_row_3 + row_height + 1;
    const int display_row_5 = display_row_4 + row_height + 1;
    const int display_row_6 = display_row_5 + row_height + 1;
    const int display_height = display_row_6 + row_height + 6;
    lv_obj_t *display = ui_settings_section_create(
        content,
        "Display & appearance",
        section_y,
        display_height);

    lv_obj_t *brightness_slider =
        ui_settings_section_add_percent_slider_row(
            display,
            "Brightness",
            "Display backlight level",
            s_display_brightness_percent,
            10,
            100,
            display_row_1,
            settings_brightness_changed_cb, &s_brightness_hint);
    settings_display_field_own(s_brightness_hint);
    settings_refresh_brightness_hint();

    s_brightness_slider=brightness_slider;
    s_brightness_value=brightness_slider?lv_obj_get_user_data(brightness_slider):NULL;
    settings_display_field_own(s_brightness_slider);settings_display_field_own(s_brightness_value);
    if (brightness_slider) {
        lv_obj_add_event_cb(
            brightness_slider,
            settings_brightness_save_cb,
            LV_EVENT_RELEASED,
            NULL);
    }

    ui_settings_section_add_divider(
        display, display_row_1 + row_height);

    settings_sleep_label = ui_settings_section_add_row(
        display,
        "Sleep timeout",
        "Tap to change display sleep behavior",
        settings_sleep_timeout_text(),
        display_row_2,
        settings_sleep_card_cb);

    s_sleep_action=settings_sleep_label?lv_obj_get_parent(settings_sleep_label):NULL;
    settings_display_field_own(settings_sleep_label);settings_display_field_own(s_sleep_action);
    ui_settings_section_add_divider(
        display, display_row_2 + row_height);


    s_theme_label = ui_settings_section_add_row(
        display,
        "Theme",
        "Tap to change the operator interface appearance",
        theme_manager_active_label(),
        display_row_3,
        settings_theme_card_cb);

    ui_settings_section_add_divider(
        display, display_row_3 + row_height);

    ui_settings_section_add_row(
        display,
        "Accent color",
        "Override the theme accent while preserving semantic colors",
        theme_manager_accent_label(),
        display_row_4,
        settings_accent_card_cb);

    ui_settings_section_add_divider(
        display, display_row_4 + row_height);

    ui_settings_section_add_row(
        display,
        "Display density",
        "Choose compact, comfortable, or spacious type and spacing",
        theme_manager_density_label(),
        display_row_5,
        settings_density_card_cb);

    ui_settings_section_add_divider(
        display, display_row_5 + row_height);

    ui_settings_section_add_row(
        display,
        "Accessibility",
        "Text, contrast, transparency, and motion preferences",
        theme_manager_accessibility_label(),
        display_row_6,
        settings_accessibility_card_cb);

    section_y += display_height + section_gap;

    /*
     * About
     */
    const int about_height =
        first_row_y + action_height + 6;

    lv_obj_t *about = ui_settings_section_create(
        content,
        "About",
        section_y,
        about_height);

    ui_settings_section_add_action_row(
        about,
        "About PrinterHMI",
        "Product information, software credits and acknowledgements",
        "View about",
        first_row_y,
        settings_about_cb,
        false);

    /* Everyday preferences first; maintenance and reference details follow.
     * Keep one order across themes while retaining their section styling. */
    lv_obj_t *sections[]={display,operator_section,connections,time_region,storage,firmware,setup,device,system,about};
    int y=0;lv_obj_update_layout(content);
    for(unsigned i=0;i<sizeof(sections)/sizeof(sections[0]);i++) {
        lv_obj_set_pos(sections[i],0,y);
        y+=lv_obj_get_height(sections[i])+(ui_theme_is_studio()?20:section_gap);
    }
    settings_display_field_own(s_timezone_label);settings_display_field_own(s_theme_label);settings_display_field_own(s_notifications_label);
    ui_settings_refresh();
}

lv_obj_t *settings_panel = NULL;
lv_obj_t *settings_sleep_label = NULL;



void ui_settings_refresh(void)
{
    if (!settings_panel) {
        return;
    }

    uint32_t epoch=s_settings_page_epoch;
    settings_system_info_refresh();
    if(epoch!=s_settings_page_epoch || !settings_panel || s_display_io_dispatching)return;
    if(s_brightness_slider && lv_slider_get_value(s_brightness_slider)!=s_display_brightness_percent)
        lv_slider_set_value(s_brightness_slider,s_display_brightness_percent,LV_ANIM_OFF);
    char value[16];snprintf(value,sizeof(value),"%d%%",s_display_brightness_percent);
    ui_value_set_text(s_brightness_value,value);
    settings_refresh_brightness_hint();
    ui_value_set_text(settings_sleep_label,settings_sleep_timeout_text());
    ui_value_set_text(s_timezone_label,timezone_config_selected_label());
}

int ui_settings_brightness_percent(void)
{
    return s_display_brightness_percent;
}


uint8_t ui_settings_sleep_timeout_minutes(void)
{
    return s_sleep_timeout_minutes;
}


bool ui_settings_restore_display_preferences(
    int brightness_percent,
    uint8_t sleep_timeout_minutes)
{
    if (s_display_io_dispatching || brightness_percent < 10 ||
        brightness_percent > 100 ||
        (sleep_timeout_minutes != 0 &&
         sleep_timeout_minutes != 5 &&
         sleep_timeout_minutes != 15 &&
         sleep_timeout_minutes != 30)) {
        return false;
    }

    if(sleep_timeout_minutes && !settings_ensure_sleep_timer())return false;

    s_display_io_dispatching=true;
    uint32_t epoch=s_settings_page_epoch;
    nvs_handle_t handle;

    esp_err_t error = nvs_open(
        SETTINGS_NVS_NAMESPACE,
        NVS_READWRITE,
        &handle);

    if (error != ESP_OK) {
        s_display_io_dispatching=false;return false;
    }

    error = nvs_set_u8(
        handle,
        SETTINGS_NVS_BRIGHTNESS_KEY,
        (uint8_t)brightness_percent);

    if (error == ESP_OK) {
        error = nvs_set_u8(
            handle,
            SETTINGS_NVS_SLEEP_KEY,
            sleep_timeout_minutes);
    }

    if (error == ESP_OK) {
        error = nvs_commit(handle);
    }

    nvs_close(handle);

    if (error != ESP_OK) {
        s_display_io_dispatching=false;return false;
    }

    s_display_brightness_percent =
        brightness_percent;

    s_saved_display_brightness_percent =
        brightness_percent;

    s_sleep_save_failed = false;
    s_sleep_timeout_minutes =
        sleep_timeout_minutes;

    if(!s_display_sleeping)(void)bsp_display_brightness_set(brightness_percent);

    if (epoch==s_settings_page_epoch && settings_sleep_label) {
        lv_label_set_text(
            settings_sleep_label,
            settings_sleep_timeout_text());
    }

    s_display_io_dispatching=false;
    if(s_display_sleeping && (s_wake_pending || sleep_timeout_minutes==0))settings_wake_display_cb(NULL);
    return true;
}


void hide_settings_tab(void)
{
    lv_obj_t *panel=settings_panel;
    if(panel){settings_page_retire();lv_obj_delete(panel);}
    ui_shell_raise();
}


static void settings_klipper_restart_cb(lv_event_t *e)
{
    (void)e;
    ui_global_estop_show_restart_confirmation();
}

void settings_reboot_cb(lv_event_t *e)
{
    if(!settings_panel || !s_reboot_action || s_display_io_dispatching || lv_obj_has_state(s_reboot_action,LV_STATE_DISABLED) ||
        (e && (lv_event_get_code(e)!=LV_EVENT_CLICKED || lv_event_get_target_obj(e)!=s_reboot_action)))return;
    ui_settings_popups_show_reboot();
}


void settings_sleep_card_cb(lv_event_t *e)
{
    if(!settings_panel || !settings_sleep_label || !s_sleep_action || s_display_io_dispatching || s_display_sleeping ||
        (e && (lv_event_get_code(e)!=LV_EVENT_CLICKED || lv_event_get_target_obj(e)!=s_sleep_action)))return;
    /* A saved timeout may be loaded before a timer could be allocated.
     * Retry that timeout without cycling or rewriting the preference. */
    bool retry_saved=s_sleep_timeout_minutes && !s_sleep_timer;
    if (!s_sleep_timer && !settings_ensure_sleep_timer()) {
        ui_toast_show(UI_STATUS_WARNING,"SLEEP TIMER UNAVAILABLE","Tap Sleep timeout again to retry.");
        return;
    }
    if (retry_saved) {
        ui_value_set_text(settings_sleep_label,settings_sleep_timeout_text());
        lv_display_trigger_activity(lv_display_get_default());
        return;
    }
    uint8_t requested=s_sleep_timeout_minutes==0?5:s_sleep_timeout_minutes==5?15:s_sleep_timeout_minutes==15?30:0;
    uint32_t epoch=s_settings_page_epoch;
    s_display_io_dispatching=true;
    bool saved=settings_save_sleep_timeout(requested);
    s_sleep_save_failed = !saved;
    if(saved)s_sleep_timeout_minutes=requested;
    if(epoch==s_settings_page_epoch){
        ui_value_set_text(settings_sleep_label,settings_sleep_timeout_text());
        if(!saved)ui_toast_show(UI_STATUS_WARNING,"SLEEP TIMEOUT NOT SAVED","The previous sleep timeout is unchanged. Tap again to retry.");
    }
    if(saved)lv_display_trigger_activity(lv_display_get_default());
    s_display_io_dispatching=false;
}
