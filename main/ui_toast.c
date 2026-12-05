#include "ui_toast.h"

#include <stdio.h>
#include <string.h>
#include "nvs.h"
#include "operator_event_log.h"
#include "moonraker_config_controller.h"
#include "ui_button.h"
#include "ui_widgets.h"
#include "ui_popup.h"
#include "ui_text_fit.h"
#include "printer_profile_health.h"
#include "ui_value_update.h"
#include "ui_form_dialog.h"

#define NOTICE_CAPACITY 4
#define NOTICE_OPEN_PRINTERS (-2)
#define NOTICE_NVS "notifications"
#define NOTICE_KEY "level"
#define NOTICE_LEGACY_KEY "confirm"

typedef struct {
    ui_status_kind_t kind;
    int destination;
    int profile_index;
    uint32_t owner, serial;
    bool essential, connection;
    char title[80], detail[320], printer[80];
} notice_t;
static notice_t s_notices[NOTICE_CAPACITY];
static unsigned s_notice_count, s_overflow;
static ui_notification_level_t s_level; /* Quiet default; errors are never disabled. */
static lv_obj_t *s_toast, *s_preference_popup, *s_preference_value, *s_preference_status;
static lv_timer_t *s_timer;
static lv_obj_t *s_level_buttons[3], *s_preference_save, *s_notice_open, *s_notice_dismiss, *s_notice_body;
static lv_obj_t *s_notice_count_label, *s_notice_overflow_label;
static uint32_t s_displayed_notice, s_next_notice;
static uint32_t s_surface_epoch,s_notice_epoch,s_preference_epoch;
static bool s_notice_dispatching,s_preference_dispatching;
static void notification_field_deleted(lv_event_t *event)
{
    lv_obj_t *target=lv_event_get_target_obj(event);
    if(target==s_preference_value)s_preference_value=NULL;
    if(target==s_preference_status)s_preference_status=NULL;
    if(target==s_preference_save)s_preference_save=NULL;
    if(target==s_notice_body)s_notice_body=NULL;
    if(target==s_notice_open)s_notice_open=NULL;
    if(target==s_notice_dismiss)s_notice_dismiss=NULL;
    if(target==s_notice_count_label)s_notice_count_label=NULL;
    if(target==s_notice_overflow_label)s_notice_overflow_label=NULL;
    for(unsigned i=0;i<3;i++)if(target==s_level_buttons[i])s_level_buttons[i]=NULL;
}
static void notification_field_own(lv_obj_t *field)
{if(field)lv_obj_add_event_cb(field,notification_field_deleted,LV_EVENT_DELETE,NULL);}
static ui_notification_level_t s_pending_level;
static void (*s_preference_changed)(void);
static void render_notice(void);
static bool retire_profile_connection_notices(int index);
static void (*s_printer_chooser_action)(void);
void ui_toast_set_printer_chooser_action(void (*action)(void)){s_printer_chooser_action=action;}

static void surface_deleted(lv_event_t *event)
{
    if(lv_event_get_target_obj(event)!=s_toast)return;
    ++s_surface_epoch;
    s_toast=s_notice_open=s_notice_dismiss=s_notice_body=NULL;
    s_notice_count_label=s_notice_overflow_label=NULL;
    s_displayed_notice=0;
    lv_timer_t *timer=s_timer;s_timer=NULL;
    if(timer)lv_timer_delete(timer);
}
static void close_surface(void)
{
    ++s_surface_epoch;
    lv_timer_t *timer=s_timer;
    lv_obj_t *object=s_toast;
    s_timer=NULL;s_toast=s_notice_open=s_notice_dismiss=s_notice_body=NULL;
    s_notice_count_label=s_notice_overflow_label=NULL;
    s_displayed_notice=0;
    if(timer)lv_timer_delete(timer);
    if(object)lv_obj_delete(object);
}
void ui_toast_close(void)
{
    ++s_notice_epoch;
    s_notice_count=s_overflow=0;
    close_surface();
}

void ui_toast_init(void)
{
    nvs_handle_t handle;
    s_level=UI_NOTIFY_QUIET;
    if(nvs_open(NOTICE_NVS,NVS_READONLY,&handle)==ESP_OK) {
        uint8_t value=0;
        esp_err_t error=nvs_get_u8(handle,NOTICE_KEY,&value);
        if(error==ESP_OK && value<=UI_NOTIFY_DETAILED) s_level=(ui_notification_level_t)value;
        else if(error==ESP_ERR_NVS_NOT_FOUND && nvs_get_u8(handle,NOTICE_LEGACY_KEY,&value)==ESP_OK && value<=1)
            s_level=value ? UI_NOTIFY_DETAILED : UI_NOTIFY_QUIET;
        nvs_close(handle);
    }
}
ui_notification_level_t ui_toast_level(void){return s_level;}
const char *ui_toast_preference_label(void){return (const char *[]){"Quiet","Standard","Detailed"}[s_level];}
bool ui_toast_set_level(ui_notification_level_t level)
{
    if(level<UI_NOTIFY_QUIET || level>UI_NOTIFY_DETAILED)return false;
    nvs_handle_t handle;
    if(nvs_open(NOTICE_NVS,NVS_READWRITE,&handle)!=ESP_OK)return false;
    esp_err_t error=nvs_set_u8(handle,NOTICE_KEY,(uint8_t)level);
    if(error==ESP_OK)error=nvs_commit(handle);
    nvs_close(handle);
    if(error!=ESP_OK)return false;
    s_level=level;
    if(level==UI_NOTIFY_QUIET) {
        unsigned kept=0;
        for(unsigned i=0;i<s_notice_count;i++) {
            if((!s_notices[i].connection || s_notices[i].kind!=UI_STATUS_INFO) &&
               (s_notices[i].kind!=UI_STATUS_INFO || s_notices[i].essential))
                s_notices[kept++]=s_notices[i];
        }
        ++s_notice_epoch;s_notice_count=kept;
        if(!kept)s_overflow=0;
        render_notice();
    } else if(level!=UI_NOTIFY_DETAILED && !s_notice_count)close_surface();
    return true;
}
static lv_obj_t *column(lv_obj_t *parent)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_width(object, LV_PCT(100));
    lv_obj_set_height(object, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(object, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(object, 8, 0);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    return object;
}
static lv_obj_t *text(lv_obj_t *parent, const char *value, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_label_set_text(label, value);
    ui_apply_custom_label_style(label, font, color);
    return label;
}
static void dismiss_current_notice(void)
{
    if(s_notice_count){
        --s_notice_count;memmove(s_notices,s_notices+1,s_notice_count*sizeof(s_notices[0]));
        ++s_notice_epoch;
    }
    if(!s_notice_count)s_overflow=0;
    uint32_t expected=s_surface_epoch+1;
    close_surface();
    if(expected==s_surface_epoch && s_notice_count && !s_toast)render_notice();
}
static bool notice_action_clicked(lv_event_t *event, lv_obj_t *button)
{
    return s_toast && button && s_notice_count && !s_notice_dispatching &&
        s_displayed_notice == s_notices[0].serial &&
        !lv_obj_has_state(button, LV_STATE_DISABLED) &&
        (!event || (lv_event_get_code(event) == LV_EVENT_CLICKED &&
            lv_event_get_target_obj(event) == button && lv_event_get_current_target_obj(event) == button));
}

static void open_notice(lv_event_t *event)
{
    if (!s_notice_body || !notice_action_clicked(event, s_notice_open)) return;
    notice_t notice=s_notices[0];
    void(*chooser)(void)=s_printer_chooser_action;
    if(notice.destination==NOTICE_OPEN_PRINTERS){
        if(!chooser)return;
        s_notice_dispatching=true;dismiss_current_notice();chooser();s_notice_dispatching=false;return;
    }
    if(notice.owner!=moonraker_config_generation() || notice.destination<0 || notice.destination>=UI_SHELL_PAGE_COUNT){
        lv_obj_t *body=s_notice_body;
        if(body)ui_popup_feedback(body,UI_STATUS_WARNING,"PRINTER CHANGED",
            "Select the printer named in this notice, then open the relevant page from the sidebar.");
        return;
    }
    s_notice_dispatching=true;
    dismiss_current_notice();
    if(notice.owner==moonraker_config_generation()){
        uint32_t epoch=s_surface_epoch;
        ui_shell_page_action((ui_shell_page_t)notice.destination);
        if(epoch==s_surface_epoch && notice.owner==moonraker_config_generation())
            ui_shell_set_active_nav(notice.destination>=UI_SHELL_PAGE_BED_MESH?UI_SHELL_PAGE_TOOLS:notice.destination);
    }
    s_notice_dispatching=false;
}
static void dismiss_notice(lv_event_t *event)
{
    if (!notice_action_clicked(event, s_notice_dismiss)) return;
    s_notice_dispatching=true;dismiss_current_notice();s_notice_dispatching=false;
}

static void update_notice_queue_labels(void)
{
    char count[48];
    snprintf(count, sizeof(count), "%u notice%s", s_notice_count, s_notice_count == 1 ? "" : "s");
    ui_value_set_text(s_notice_count_label, count);
    if (s_overflow && s_notice_body && !s_notice_overflow_label) {
        s_notice_overflow_label = text(s_notice_body,
            "Additional notices are recorded in Event History.", UI_FONT_CAPTION, UI_WARN);
        notification_field_own(s_notice_overflow_label);
    }
}

static void render_notice_content(bool rebuild)
{
    /* Queue changes behind the displayed item must not destroy its buttons
     * or reset its scroll position, including during a press. */
    const bool links = s_notice_count &&
        (s_notices[0].destination >= 0 || s_notices[0].destination == NOTICE_OPEN_PRINTERS);
    if (!rebuild && s_toast && s_notice_count && s_notice_body && s_notice_count_label &&
        s_notice_dismiss && (!links || s_notice_open) && s_displayed_notice == s_notices[0].serial) {
        update_notice_queue_labels();
        return;
    }
    uint32_t expected=s_surface_epoch+1;
    close_surface();
    if(expected!=s_surface_epoch || s_toast || !s_notice_count)return;
    notice_t displayed=s_notices[0];
    const notice_t *notice=&displayed;
    int width = lv_display_get_horizontal_resolution(NULL) - 32;
    int height = lv_display_get_vertical_resolution(NULL) - 32;
    if (width > 520) width = 520;
    if (height > 260) height = 260;
    s_toast = lv_obj_create(lv_layer_top());
    if(!s_toast)return;
    ++s_surface_epoch;
    s_displayed_notice=notice->serial;
    ui_apply_popup_style(s_toast);
    lv_obj_set_size(s_toast, width, height);
    lv_obj_align(s_toast, LV_ALIGN_BOTTOM_RIGHT, -16, -16);
    lv_obj_set_flex_flow(s_toast, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(s_toast, 12, 0);
    lv_obj_set_style_pad_row(s_toast, 8, 0);
    lv_obj_set_style_border_color(s_toast, ui_status_color(notice->kind), 0);
    lv_obj_remove_flag(s_toast, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_toast, surface_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = column(s_toast);
    s_notice_body=body;notification_field_own(body);
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_grow(body, 1);
    lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    text(body, notice->printer, UI_FONT_CAPTION, UI_TEXT_DIM);
    text(body, notice->title, UI_FONT_BODY_LARGE, ui_status_color(notice->kind));
    text(body, notice->detail, UI_FONT_BODY, UI_TEXT);
    bool compact = width < 380;
    lv_obj_t *footer = column(s_toast);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (compact) lv_obj_set_style_pad_column(footer, 8, 0);
    s_notice_count_label = text(compact ? body : footer, "", UI_FONT_CAPTION, UI_TEXT_DIM);
    notification_field_own(s_notice_count_label);
    if (!compact) {
        lv_obj_set_width(s_notice_count_label, 0);
        lv_obj_set_flex_grow(s_notice_count_label, 1);
    }
    update_notice_queue_labels();
    if(notice->destination>=0 || notice->destination==NOTICE_OPEN_PRINTERS) {
        const char *name = notice->destination == NOTICE_OPEN_PRINTERS ? "Open Printers" :
            notice->destination == UI_SHELL_PAGE_CONSOLE ? "Open Console" :
            notice->destination == UI_SHELL_PAGE_PRINTER ? "Open Printer" : "Open Page";
        s_notice_open = ui_button_create(footer, UI_BUTTON_OUTLINED, name);
        if (s_notice_open) {
            lv_obj_set_size(s_notice_open, compact ? 0 : 144, 48);
            if (compact) lv_obj_set_flex_grow(s_notice_open, 1);
            notification_field_own(s_notice_open);
            lv_obj_add_event_cb(s_notice_open, open_notice, LV_EVENT_CLICKED, NULL);
        }
    }
    s_notice_dismiss = ui_button_create(footer, UI_BUTTON_CLOSE, "Dismiss");
    if (s_notice_dismiss) {
        lv_obj_set_size(s_notice_dismiss, compact && s_notice_open ? 0 : 128, 48);
        if (compact && s_notice_open) lv_obj_set_flex_grow(s_notice_dismiss, 1);
        notification_field_own(s_notice_dismiss);
        lv_obj_add_event_cb(s_notice_dismiss, dismiss_notice, LV_EVENT_CLICKED, NULL);
    }
    if (s_notice_open) ui_text_fit_single_line(lv_obj_get_child(s_notice_open, 0), UI_FONT_BODY);
    if (s_notice_dismiss) ui_text_fit_single_line(lv_obj_get_child(s_notice_dismiss, 0), UI_FONT_BODY_LARGE);
}
static void render_notice(void) { render_notice_content(false); }

void ui_toast_refresh_appearance(void)
{
    /* Page recreation does not own this top-layer surface. Keep the notice
     * queue and captured printer/action context, but rebuild visible faults
     * with the current theme and font metrics. A brief optional confirmation
     * can retire with the old appearance instead of restarting its timer. */
    if (!s_toast) return;
    if (s_notice_count) render_notice_content(true);
    else close_surface();
}

static void toast_timer_cb(lv_timer_t *timer)
{
    if(timer!=s_timer || !s_timer || !s_toast)return;
    close_surface();
}
static bool optional(ui_status_kind_t kind)
{
    return kind == UI_STATUS_OK || kind == UI_STATUS_NEUTRAL;
}
static void toast_show_named(ui_status_kind_t kind, const char *title, const char *detail, int destination, bool essential, const char *printer, int profile_index, bool connection)
{
    if (!printer || !printer[0]) printer = "PrinterHMI";
    if (optional(kind)) {
        if (s_level!=UI_NOTIFY_DETAILED || s_notice_count) return;
        uint32_t expected=s_surface_epoch+1;
        close_surface();
        if(expected!=s_surface_epoch || s_toast || s_notice_count)return;
        int width = lv_display_get_horizontal_resolution(NULL) - 32;
        if (width > 520) width = 520;
        s_toast = lv_obj_create(lv_layer_top());
        if(!s_toast)return;
        ++s_surface_epoch;
        ui_apply_popup_style(s_toast);
        lv_obj_set_width(s_toast, width);
        lv_obj_set_height(s_toast, LV_SIZE_CONTENT);
        lv_obj_align(s_toast, LV_ALIGN_BOTTOM_RIGHT, -16, -16);
        lv_obj_set_flex_flow(s_toast, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(s_toast, 12, 0);
        lv_obj_set_style_pad_row(s_toast, 4, 0);
        lv_obj_remove_flag(s_toast, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(s_toast, surface_deleted, LV_EVENT_DELETE, NULL);
        text(s_toast, title ? title : "", UI_FONT_BODY_LARGE, ui_status_color(kind));
        s_timer = lv_timer_create(toast_timer_cb, 2600, NULL);
        if (s_timer) lv_timer_set_repeat_count(s_timer, 1);
        else close_surface();
        return;
    }
    notice_t notice = {.kind = kind, .profile_index = profile_index, .destination = destination, .owner = moonraker_config_generation(), .essential = essential, .connection = connection};
    snprintf(notice.title, sizeof(notice.title), "%s", title ? title : "");
    snprintf(notice.detail, sizeof(notice.detail), "%s", detail ? detail : "");
    snprintf(notice.printer, sizeof(notice.printer), "%s", printer);
    for (unsigned i = 0; i < s_notice_count; ++i) {
        if (s_notices[i].connection == connection && s_notices[i].kind == kind && s_notices[i].profile_index==profile_index && s_notices[i].destination==destination && s_notices[i].owner==notice.owner && !strcmp(s_notices[i].title, notice.title) &&
            !strcmp(s_notices[i].detail, notice.detail) && !strcmp(s_notices[i].printer, notice.printer)) {
            render_notice();
            return;
        }
    }
    uint32_t epoch=s_notice_epoch;
    operator_event_log_add(kind == UI_STATUS_DANGER ? OPERATOR_EVENT_ERROR :
        kind == UI_STATUS_WARNING ? OPERATOR_EVENT_WARNING : OPERATOR_EVENT_INFO,
        "%s: %s | %s", printer, notice.title, notice.detail);
    if(epoch!=s_notice_epoch || notice.owner!=moonraker_config_generation())return;
    /* Quiet suppresses routine event cards, not their Event History record. */
    if(s_level==UI_NOTIFY_QUIET && kind==UI_STATUS_INFO && (connection || !essential)) {
        /* Recovery has retired the previous offline warning. Quiet dismisses
         * that card without replacing it with a new online/recovered card. */
        if(connection)render_notice();
        return;
    }
    unsigned priority=kind==UI_STATUS_DANGER?2:kind==UI_STATUS_WARNING?1:0;
    if (s_notice_count == NOTICE_CAPACITY) {
        ++s_overflow;
        int retire=-1;
        for(int i=(int)s_notice_count-1;i>=0;i--) {
            unsigned existing=s_notices[i].kind==UI_STATUS_DANGER?2:
                s_notices[i].kind==UI_STATUS_WARNING?1:0;
            if(existing<=priority){retire=i;break;}
        }
        if(retire<0){render_notice();return;}
        memmove(s_notices+retire,s_notices+retire+1,
            (s_notice_count-(unsigned)retire-1)*sizeof(s_notices[0]));
        --s_notice_count; /* Retired notice remains in Event History. */
    }
    unsigned position=0;
    if(kind!=UI_STATUS_DANGER) {
        while(position<s_notice_count) {
            unsigned existing=s_notices[position].kind==UI_STATUS_DANGER?2:
                s_notices[position].kind==UI_STATUS_WARNING?1:0;
            if(existing<priority)break;
            position++;
        }
    }
    memmove(s_notices + position + 1, s_notices + position,
        (s_notice_count - position) * sizeof(s_notices[0]));
    if (++s_next_notice == 0) ++s_next_notice;
    notice.serial=s_next_notice;
    s_notices[position] = notice; ++s_notice_count;++s_notice_epoch;
    render_notice();
}
static void toast_show(ui_status_kind_t kind, const char *title, const char *detail, int destination, bool essential)
{
    toast_show_named(kind, title, detail, destination, essential,
                     moonraker_config_active_profile_name(), moonraker_config_active_profile_index(), false);
}

void ui_toast_show(ui_status_kind_t kind,const char *title,const char *detail)
{
    toast_show(kind,title,detail,-1,false);
}
void ui_toast_show_link(ui_status_kind_t kind,const char *title,const char *detail,ui_shell_page_t page)
{
    toast_show(kind,title,detail,page>=0 && page<UI_SHELL_PAGE_COUNT ? (int)page : -1,false);
}
static void preferences_deleted(lv_event_t *event)
{
    if(lv_event_get_target_obj(event)!=s_preference_popup)return;
    ++s_preference_epoch;
    s_preference_popup=s_preference_value=s_preference_status=s_preference_save=NULL;
    s_preference_changed=NULL;memset(s_level_buttons,0,sizeof(s_level_buttons));
}
void ui_toast_preferences_close(void)
{
    lv_obj_t *popup=s_preference_popup;
    if(popup)++s_preference_epoch;
    s_preference_popup=s_preference_value=s_preference_status=s_preference_save=NULL;
    s_preference_changed=NULL;memset(s_level_buttons,0,sizeof(s_level_buttons));
    if(popup)lv_obj_delete(popup);
}
static void preference_close(lv_event_t *event){(void)event;ui_toast_preferences_close();}
static void preference_toggle(lv_event_t *event)
{
    if(!s_preference_popup || s_preference_dispatching)return;
    unsigned level=event?(unsigned)(uintptr_t)lv_event_get_user_data(event):((unsigned)s_pending_level+1)%3;
    if(level>=3 || !s_level_buttons[level] ||
        (event && (lv_event_get_code(event)!=LV_EVENT_CLICKED || lv_event_get_target_obj(event)!=s_level_buttons[level])))return;
    s_pending_level=(ui_notification_level_t)level;
    for(unsigned i=0;i<3;i++){
        if(!s_level_buttons[i])continue;
        ui_button_set_filter_active(s_level_buttons[i], i == level);
        char text[32];snprintf(text,sizeof(text),"%s%s",i==level?LV_SYMBOL_OK " ":"",(const char*[]){"Quiet","Standard","Detailed"}[i]);
        ui_value_set_text(lv_obj_get_child(s_level_buttons[i],0),text);
    }
}
static void preference_save(lv_event_t *event)
{
    if(!s_preference_popup || !s_preference_save || s_preference_dispatching || (unsigned)s_pending_level>=3 || !s_level_buttons[s_pending_level] ||
        (event && (lv_event_get_code(event)!=LV_EVENT_CLICKED || lv_event_get_target_obj(event)!=s_preference_save)))return;
    uint32_t epoch=s_preference_epoch;
    ui_notification_level_t level=s_pending_level;
    void(*changed)(void)=s_preference_changed;
    s_preference_dispatching=true;
    bool saved=ui_toast_set_level(level);
    if(epoch!=s_preference_epoch){s_preference_dispatching=false;return;}
    if(!saved){
        if(s_preference_status){ui_value_set_text(s_preference_status,"Could not save. Your previous setting is unchanged.");lv_obj_scroll_to_view(s_preference_status,LV_ANIM_OFF);}
        s_preference_dispatching=false;return;
    }
    ui_toast_preferences_close();
    if(s_preference_epoch==epoch+1 && changed)changed();
    s_preference_dispatching=false;
}

void ui_toast_preferences_show(void (*changed)(void))
{
    if (s_preference_popup) { lv_obj_move_foreground(s_preference_popup); return; }
    int width = lv_display_get_horizontal_resolution(NULL) - 32;
    int height = lv_display_get_vertical_resolution(NULL) - 32;
    if (width > 760) width = 760;
    if (height > 520) height = 520;
    s_preference_popup = ui_popup_create(lv_layer_top(), width, height, UI_POPUP_STANDARD);
    if (!s_preference_popup) return;
    ++s_preference_epoch;
    s_preference_changed = changed; s_pending_level = s_level;
    lv_obj_add_event_cb(s_preference_popup, preferences_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_set_flex_flow(s_preference_popup, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(s_preference_popup, UI_PAD_POPUP, 0);
    lv_obj_set_style_pad_row(s_preference_popup, UI_GAP_ROW, 0);
    lv_obj_remove_flag(s_preference_popup, LV_OBJ_FLAG_SCROLLABLE);
    text(s_preference_popup, "Notifications", UI_FONT_TITLE, UI_TEXT);
    ui_form_divide_title(s_preference_popup);
    lv_obj_t *body = column(s_preference_popup);
    lv_obj_set_height(body, 0); lv_obj_set_flex_grow(body, 1);
    lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_pad_row(body, UI_GAP_ROW, 0);
    text(body, "Applies to every printer, page and theme. Local validation and progress remain visible at every level.", UI_FONT_CAPTION, UI_TEXT_DIM);
    static const char *descriptions[] = {
        "Connection loss, paused prints, warnings and errors. Recovery goes to Event History.",
        "Everything in Quiet, plus connection recovery and routine print events.",
        "Everything in Standard, plus routine confirmations.",
    };
    for(unsigned i=0;i<3;i++) {
        s_level_buttons[i]=ui_popup_add_selectable_row(body,
            (const char *[]){"Quiet","Standard","Detailed"}[i], 0, 0, 1, 48,
            preference_toggle, (void *)(uintptr_t)i);
        notification_field_own(s_level_buttons[i]);
        lv_obj_set_size(s_level_buttons[i],LV_PCT(100),LV_SIZE_CONTENT);
        lv_obj_set_style_min_height(s_level_buttons[i],48,0);
        lv_obj_set_flex_flow(s_level_buttons[i],LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_hor(s_level_buttons[i],UI_PAD_CARD,0);
        lv_obj_set_style_pad_ver(s_level_buttons[i],10,0);
        lv_obj_set_style_pad_row(s_level_buttons[i],4,0);
        lv_obj_t *label=lv_obj_get_child(s_level_buttons[i],0);
        lv_obj_set_width(label,LV_PCT(100));
        lv_label_set_long_mode(label,LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_LEFT,0);
        lv_obj_t *description=text(s_level_buttons[i],descriptions[i],UI_FONT_CAPTION,UI_TEXT_DIM);
        lv_obj_set_style_text_align(description,LV_TEXT_ALIGN_LEFT,0);
        ui_button_set_filter_active(s_level_buttons[i], i == (unsigned)s_pending_level);
        if(i==(unsigned)s_pending_level) {
            lv_label_set_text_fmt(lv_obj_get_child(s_level_buttons[i],0),LV_SYMBOL_OK " %s",(const char *[]){"Quiet","Standard","Detailed"}[i]);
        }
    }
    s_preference_value=lv_obj_get_child(s_level_buttons[s_pending_level],0);
    notification_field_own(s_preference_value);
    s_preference_status = text(body, "Dismiss acknowledges a notice; it does not clear a printer fault.", UI_FONT_CAPTION, UI_TEXT_DIM);
    notification_field_own(s_preference_status);
    lv_obj_t *footer = column(s_preference_popup);
    ui_apply_divider_border(footer, LV_BORDER_SIDE_TOP);
    lv_obj_set_style_pad_top(footer, 8, 0);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(footer, 8, 0);
    lv_obj_t *cancel = ui_button_create(footer, UI_BUTTON_CANCEL, "Cancel");
    lv_obj_set_size(cancel, 128, 48); lv_obj_set_flex_grow(cancel, 1); lv_obj_add_event_cb(cancel, preference_close, LV_EVENT_CLICKED, NULL);
    lv_obj_t *save = ui_button_create(footer, UI_BUTTON_PRIMARY, "Save");
    s_preference_save=save;notification_field_own(save);
    lv_obj_set_size(save, 128, 48); lv_obj_set_flex_grow(save, 1); lv_obj_add_event_cb(save, preference_save, LV_EVENT_CLICKED, NULL);
}

/* Connection cards require sustained loss; short reconnects still disable
 * live controls immediately but should not interrupt the operator. */
#define CONNECTION_LOSS_NOTICE_MS 10000u
#define CONNECTION_RECOVERY_NOTICE_MS 3000u

/* A reachable Moonraker can temporarily lack fresh Klipper status. */
static bool printer_reachable(const moonraker_state_t *state)
{
    return state->moonraker_ok || state->live_data_ok;
}

/* Observe only this owner; boot/printer selection establishes a baseline,
 * not a fabricated disconnect or print event. No per-telemetry-poll notices. */
void ui_toast_observe_printer(const moonraker_state_t *state)
{
    static uint32_t owner,candidate_since;
    static int owner_profile = -1;
    static bool initialized,armed,live,candidate,last_sample_live;
    static bool completed,active_candidate,gap_reachable;
    static uint32_t active_since, klipper_lost_since;
    static bool klipper_lost, klipper_notified;
    static char previous[32],fault[32];
    static char previous_file[sizeof(state->printer_file)];
    if(!state)return;
    uint32_t current=moonraker_config_generation(),now=lv_tick_get();
    bool reachable=printer_reachable(state);
    if(!initialized || owner!=current) {
        int profile = moonraker_config_active_profile_index();
        bool retired = initialized && owner_profile == profile &&
            retire_profile_connection_notices(profile);
        owner_profile=profile;
        owner=current;initialized=true;armed=false;live=false;
        candidate=reachable;candidate_since=now;
        last_sample_live=state->live_data_ok;
        completed=state->live_data_ok && !strcmp(state->printer_state,"complete");
        active_candidate=false;
        gap_reachable=state->live_data_ok;
        snprintf(previous_file,sizeof(previous_file),"%s",state->live_data_ok?state->printer_file:"");
        klipper_lost=klipper_notified=false;
        fault[0]=0;
        snprintf(previous,sizeof(previous),"%s",state->printer_state);
        if(retired)render_notice();
        return;
    }
    if(candidate!=reachable) {
        candidate=reachable;candidate_since=now;
    }
    /* Selection/bootstrap is not a lost connection. Establish a confirmed
     * reachability baseline first, then debounce connection changes. */
    bool established_now=false;
    if((uint32_t)(now-candidate_since)>=(candidate ? CONNECTION_RECOVERY_NOTICE_MS : CONNECTION_LOSS_NOTICE_MS)) {
        if(!armed && candidate) {
            armed=true;live=true;established_now=true;
        } else if(armed && live!=candidate) {
            live=candidate;
            /* Replace this owner's previous connection notice on every
             * transition, including repeated loss/recovery without Dismiss. */
            retire_profile_connection_notices(moonraker_config_active_profile_index());
            if(live) {
                toast_show_named(UI_STATUS_INFO,"PRINTER RECONNECTED",
                    "Moonraker is reachable again. Review live printer status before resuming work.",UI_SHELL_PAGE_PRINTER,true,
                    moonraker_config_active_profile_name(),moonraker_config_active_profile_index(),true);
            } else {
                toast_show_named(UI_STATUS_WARNING,"PRINTER OFFLINE",
                    "Moonraker is unreachable. Printing may still be running; check the printer and its connection.",UI_SHELL_PAGE_PRINTER,true,
                    moonraker_config_active_profile_name(),moonraker_config_active_profile_index(),true);
            }
            established_now=true;
        }
    }
    /* Klipper shutdown and print errors require attention even if live
     * printing telemetry is no longer available, while Moonraker is reachable. */
    bool reported_fault=!strcmp(state->printer_state,"shutdown") || !strcmp(state->printer_state,"error");
    if(armed && (state->live_data_ok || state->moonraker_ok)) {
        if(reported_fault && strcmp(fault,state->printer_state)) {
            snprintf(fault,sizeof(fault),"%s",state->printer_state);
            ui_toast_show_link(UI_STATUS_DANGER,
                !strcmp(fault,"shutdown")?"PRINTER SHUTDOWN":"PRINTER ERROR",
                "Review the reported error in Console. Resolve the cause before restarting or resuming.",UI_SHELL_PAGE_CONSOLE);
        } else if(!reported_fault && state->live_data_ok) fault[0]=0;
    }
    /* A Klipper lifecycle loss is distinct from the Moonraker socket. */
    bool klipper_disconnected=state->moonraker_ok && !state->live_data_ok &&
        !strcmp(state->printer_state,"disconnected");
    if (armed && klipper_disconnected) {
        if (!klipper_lost) { klipper_lost=true;klipper_lost_since=now; }
        if (!klipper_notified && (uint32_t)(now-klipper_lost_since)>=CONNECTION_LOSS_NOTICE_MS) {
            klipper_notified=true;
            ui_toast_show_link(UI_STATUS_WARNING,"KLIPPER DISCONNECTED",
                "Moonraker is reachable, but Klipper has not returned. Check Console and the printer.",
                UI_SHELL_PAGE_CONSOLE);
        }
    } else {
        klipper_lost=false;
        klipper_notified=false;
    }
    bool fresh=state->live_data_ok;
    bool printing=!strcmp(state->printer_state,"printing");
    bool paused=!strcmp(state->printer_state,"paused");
    bool complete=!strcmp(state->printer_state,"complete");
    if (!fresh || (!printing && !paused)) active_candidate=false;
    /* If status resumes with completion for the same observed job, report
     * it even without consecutive fresh samples. An unreachable sample
     * breaks continuity, as does a printer/profile change. */
    bool same_job_finished=complete && gap_reachable && previous_file[0] &&
        !strcmp(previous_file,state->printer_file) &&
        (!strcmp(previous,"printing") || !strcmp(previous,"paused"));
    bool notify=armed && !established_now && live && fresh &&
        (last_sample_live || same_job_finished);
    last_sample_live=fresh;
    if (!fresh) {
        gap_reachable=gap_reachable && reachable;
        return;
    }
    gap_reachable=reachable;
    /* After completion, brief returns to printing/paused are not a new job.
     * Job revision is unsuitable here: it advances on state and link churn. */
    if (completed && (printing || paused)) {
        if (!active_candidate) { active_candidate=true;active_since=now; }
        if ((uint32_t)(now-active_since)<2000u) return;
        completed=false;
        active_candidate=false;
    }
    const char *title=NULL;
    if (notify && strcmp(previous,state->printer_state)) {
        title=printing ? (!strcmp(previous,"paused") ? "PRINT RESUMED" : "PRINT STARTED") :
            paused ? "PRINT PAUSED" :
            complete && !completed ? "PRINT COMPLETE" :
            !strcmp(state->printer_state,"cancelled") ? "PRINT CANCELLED" : NULL;
    }
    if (complete) completed=true;
    snprintf(previous_file,sizeof(previous_file),"%s",state->printer_file);
    snprintf(previous,sizeof(previous),"%s",state->printer_state);
    if (title) {
        if (complete) {
            operator_event_log_add(OPERATOR_EVENT_INFO, "%s: PRINT COMPLETE | Open Printer to review this job.",
                                   moonraker_config_active_profile_name());
            return;
        }
        ui_toast_show_link(paused?UI_STATUS_WARNING:UI_STATUS_INFO,title,
            paused?"The print needs attention. Open Printer for controls or filament recovery.":"Open Printer to review this job.",UI_SHELL_PAGE_PRINTER);
    }
}

/* Retire current connection cards, preserving their Event History records and
 * unrelated print/fault notices. A reused profile slot is a new context. */
static bool retire_profile_connection_notices(int index)
{
    unsigned kept = 0;
    for (unsigned i = 0; i < s_notice_count; ++i) {
        if (s_notices[i].connection && s_notices[i].profile_index == index) continue;
        s_notices[kept++] = s_notices[i];
    }
    if (kept == s_notice_count) return false;
    s_notice_count = kept;
    if (!kept) s_overflow = 0;
    ++s_notice_epoch;
    return true;
}

typedef struct {
    int port;
    bool secure_transport;
    char name[MOONRAKER_CONFIG_NAME_LENGTH];
    char host[MOONRAKER_CONFIG_HOST_LENGTH];
    char api_key[MOONRAKER_CONFIG_API_KEY_LENGTH];
} notification_profile_identity_t;

static bool notification_profile_equal(const notification_profile_identity_t *left,
    const moonraker_profile_t *right)
{
    return left->port == right->port &&
        left->secure_transport == right->secure_transport &&
        !strcmp(left->name, right->name) && !strcmp(left->host, right->host) &&
        !strcmp(left->api_key, right->api_key);
}

void ui_toast_observe_profiles(const moonraker_state_t *active_state)
{
    typedef struct {
        bool configured, armed, online, candidate, losing;
        uint32_t loss_since;
        uint32_t candidate_since;
        notification_profile_identity_t identity;
    } profile_observer_t;
    static profile_observer_t observed[MOONRAKER_CONFIG_MAX_PROFILES];
    static int previous_active = -1;
    static uint32_t previous_generation;
    int active = moonraker_config_active_profile_index();
    uint32_t generation = moonraker_config_generation(), now = lv_tick_get();
    bool selected = active != previous_active || generation != previous_generation;
    previous_active = active;
    previous_generation = generation;
    bool retired = false;
    for (int index = 0; index < MOONRAKER_CONFIG_MAX_PROFILES; ++index) {
        profile_observer_t *last = &observed[index];
        const moonraker_profile_t *profile = moonraker_config_profile(index);
        if (!profile || !profile->configured) {
            retired = retire_profile_connection_notices(index) || retired;
            memset(last, 0, sizeof(*last));
            continue;
        }
        if (!last->configured || !notification_profile_equal(&last->identity, profile)) {
            retired = retire_profile_connection_notices(index) || retired;
            memset(last, 0, sizeof(*last));
            last->configured = true;
            /* Keep only connection identity; camera URLs are unrelated. */
            last->identity.port = profile->port;
            last->identity.secure_transport = profile->secure_transport;
            snprintf(last->identity.name, sizeof(last->identity.name), "%s", profile->name);
            snprintf(last->identity.host, sizeof(last->identity.host), "%s", profile->host);
            snprintf(last->identity.api_key, sizeof(last->identity.api_key), "%s", profile->api_key);
        }
        if (index == active) {
            last->losing = false;
            /* Active notifications already have their own debounce. Keep the
             * confirmed baseline when that printer later becomes inactive. */
            if (active_state) {
                bool candidate = printer_reachable(active_state);
                if (selected || candidate != last->candidate) {
                    last->candidate = candidate;
                    last->candidate_since = now;
                }
                /* A selection/bootstrap gap is not a confirmed loss. Match
                 * the active connection observer's sustained-loss debounce. */
                if ((uint32_t)(now - last->candidate_since) >= (candidate ? CONNECTION_RECOVERY_NOTICE_MS : CONNECTION_LOSS_NOTICE_MS)) {
                    if (candidate) last->armed = true;
                    if (last->armed) last->online = candidate;
                }
            }
            continue;
        }
        bool known = false;
        bool online = printer_profile_health_get(index, &known);
        if (!known) {
            last->losing = false;
            continue; /* Verification breaks continuous evidence of loss. */
        }
        if (online) last->losing = false;
        if (online && !printer_profile_health_live_state_fresh(index, 5000000LL)) continue;
        if (!last->armed) {
            if (online) last->armed = last->online = true;
            continue; /* Initial discovery is not a disconnect/recovery event. */
        }
        if (last->online == online) continue;
        if (!online) {
            if (!last->losing) { last->losing = true; last->loss_since = now; }
            if ((uint32_t)(now - last->loss_since) < CONNECTION_LOSS_NOTICE_MS) continue;
        }
        last->losing = false;
        last->online = online;
        /* Retire this printer's previous connection card, including one
         * captured before the operator selected another active profile. */
        retire_profile_connection_notices(index);
        toast_show_named(online ? UI_STATUS_INFO : UI_STATUS_WARNING,
            online ? "PRINTER RECONNECTED" : "PRINTER OFFLINE",
            online ? "Live status is available again. Open Printers to review this printer."
                   : "This printer is unavailable. A print may still be running; check the printer and its connection.",
            NOTICE_OPEN_PRINTERS, true, profile->name, index, true);
    }
    if (retired) render_notice();
}
