#include "ui_event_history_popup.h"
#include "ui_text.h"

#include <stdio.h>
#include <time.h>

#include "lvgl.h"
#include "operator_event_log.h"
#include "ui_popup.h"
#include "ui_form_dialog.h"
#include "ui_theme.h"
#include "ui_button.h"
#include "ui_widgets.h"
#include "ui_responsive_layout.h"
#include "ui_text_fit.h"

static lv_obj_t *s_popup = NULL;
static lv_obj_t *s_list = NULL;
static uint32_t s_history_epoch;
static bool s_rebuilding;
static lv_timer_t *s_refresh_timer = NULL;
static size_t s_rendered_count = SIZE_MAX;
/* Only the locked UI refresh uses this bounded scratch space. */
static operator_event_t s_snapshot[OPERATOR_EVENT_LOG_CAPACITY];
static uint32_t s_rendered_sequence = 0;
static lv_obj_t *s_follow_button;
static lv_obj_t *s_clear_button, *s_close_button;
static lv_obj_t *s_clear_review, *s_clear_accept, *s_clear_cancel;
static bool s_follow_live = true;
static bool s_programmatic_scroll;


static const char *event_level_text(
    operator_event_level_t level)
{
    switch (level) {
    case OPERATOR_EVENT_ERROR:
        return "Error";

    case OPERATOR_EVENT_WARNING:
        return "Warning";

    case OPERATOR_EVENT_INFO:
    default:
        return "Info";
    }
}


static lv_color_t event_level_color(
    operator_event_level_t level)
{
    switch (level) {
    case OPERATOR_EVENT_ERROR:
        return UI_DANGER_BRIGHT;

    case OPERATOR_EVENT_WARNING:
        return UI_WARN;

    case OPERATOR_EVENT_INFO:
    default:
        return UI_TEXT_DIM;
    }
}


static void format_event_time(
    const operator_event_t *event,
    char *output,
    size_t output_size)
{
    if (!event || !output || output_size == 0) {
        return;
    }

    if (event->timestamp >= 1700000000) {
        struct tm local_time = {0};

        localtime_r(
            &event->timestamp,
            &local_time);

        strftime(
            output,
            output_size,
            "%I:%M:%S %p",
            &local_time);
        return;
    }

    uint32_t seconds = event->uptime_seconds;
    uint32_t hours = seconds / 3600U;
    uint32_t minutes = (seconds / 60U) % 60U;
    seconds %= 60U;

    snprintf(
        output,
        output_size,
        "+%02u:%02u:%02u",
        (unsigned)hours,
        (unsigned)minutes,
        (unsigned)seconds);
}


static bool append_event_row(lv_obj_t *list, const operator_event_t *event)
{
    char time_text[24] = "";
    char metadata[48];

    format_event_time(
        event,
        time_text,
        sizeof(time_text));

    snprintf(metadata,sizeof(metadata),"%s  %s",time_text,event_level_text(event->level));
    lv_obj_t *row=lv_obj_create(list);
    if (!row) return false;
    lv_obj_remove_style_all(row);
    lv_obj_clear_flag(row,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(row,LV_PCT(100),LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row,LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(row,12,0);
    lv_obj_set_style_pad_row(row,6,0);
    lv_obj_set_style_border_width(row,1,0);
    lv_obj_set_style_border_color(row,UI_BORDER_SOFT,0);
    lv_obj_set_style_radius(row,UI_RADIUS_ACTION,0);
    if(!ui_theme_is_studio()) {
        ui_apply_surface_role(row,UI_SURFACE_SECTION);
        lv_obj_set_style_pad_all(row,12,0);
        lv_obj_set_style_pad_row(row,6,0);
    }
    if(ui_theme_is_studio()) {
        ui_apply_surface_role(row,UI_SURFACE_TRANSPARENT);
        ui_apply_divider_border(row,LV_BORDER_SIDE_BOTTOM);
        lv_obj_set_style_pad_all(row,12,0);
    }
    lv_obj_t *meta=lv_label_create(row);
    if (!meta) { lv_obj_delete(row); return false; }
    lv_label_set_text(meta,metadata);lv_obj_set_width(meta,LV_PCT(100));
    lv_label_set_long_mode(meta,LV_LABEL_LONG_WRAP);
    ui_apply_custom_label_style(meta,UI_FONT_CAPTION,event_level_color(event->level));
    lv_obj_t *label=lv_label_create(row);
    if (!label) { lv_obj_delete(row); return false; }
    lv_label_set_text(label,event->message);lv_obj_set_width(label,LV_PCT(100));
    lv_label_set_long_mode(label,LV_LABEL_LONG_WRAP);
    ui_apply_custom_label_style(label,UI_FONT_BODY,UI_TEXT);
    return true;
}

static bool history_current(uint32_t epoch, const lv_obj_t *list)
{
    return s_popup && s_list == list && epoch == s_history_epoch;
}

static void refresh_event_list(void)
{
    if (!s_popup || !s_list || s_rebuilding) return;
    s_rebuilding=true;
    lv_obj_t *list=s_list;
    uint32_t epoch=s_history_epoch;
    size_t count;
    size_t known_count = s_rendered_count;
    if (lv_obj_get_child_count(list) != (known_count ? known_count : 1)) known_count = SIZE_MAX;
    if (!operator_event_log_snapshot(s_snapshot, known_count, s_rendered_sequence, &count) ||
        !history_current(epoch,list)) goto finished;

    /* Find the previously newest row in the new ring. Everything shared
     * stays in place; delete only expired rows and append only new ones. */
    size_t keep=0, next=0;
    if (s_rendered_count && s_rendered_count<=OPERATOR_EVENT_LOG_CAPACITY &&
        lv_obj_get_child_count(list)==s_rendered_count) {
        for(size_t i=0;i<count;i++) {
            if (s_snapshot[i].sequence!=s_rendered_sequence) continue;
            if (i+1<=s_rendered_count) keep=next=i+1;
            break;
        }
    }
    size_t remove=keep ? s_rendered_count-keep : lv_obj_get_child_count(list);
    s_rendered_count=SIZE_MAX; /* An incomplete update must retry. */
    for(size_t i=0;i<remove;i++) {
        lv_obj_delete(lv_obj_get_child(list,0));
        if (!history_current(epoch,list)) goto finished;
    }

    if (!count) {
        lv_obj_t *empty=lv_label_create(list);
        if (!empty) goto finished;
        lv_label_set_text(empty,ui_text("No operator events have been recorded."));
        lv_obj_set_width(empty,LV_PCT(100));
        lv_label_set_long_mode(empty,LV_LABEL_LONG_WRAP);
        ui_apply_custom_label_style(empty,UI_FONT_BODY,UI_TEXT_DIM);
    }
    for(size_t i=next;i<count;i++) {
        if (!append_event_row(list,&s_snapshot[i]) || !history_current(epoch,list)) goto finished;
    }
    s_rendered_count=count;
    s_rendered_sequence=count ? s_snapshot[count-1].sequence : 0;
    lv_obj_update_layout(list);
    if (count && s_follow_live && history_current(epoch,list))
        lv_obj_scroll_to_view(lv_obj_get_child(list,-1),LV_ANIM_OFF);

finished:
    s_rebuilding=false;
}


static void history_field_deleted(lv_event_t *event)
{
    lv_obj_t *target=lv_event_get_target_obj(event);
    if(target==s_list){s_list=NULL;if(s_refresh_timer)lv_timer_delete(s_refresh_timer);s_refresh_timer=NULL;}
    else if(target==s_follow_button)s_follow_button=NULL;
    else if(target==s_clear_button)s_clear_button=NULL;
    else if(target==s_close_button)s_close_button=NULL;
    else if(target==s_clear_accept)s_clear_accept=NULL;
    else if(target==s_clear_cancel)s_clear_cancel=NULL;
    else return;
    ++s_history_epoch;
    if (!s_list) {s_rendered_count=SIZE_MAX;s_rendered_sequence=0;}
}
static void refresh_timer_cb(lv_timer_t *timer)
{
    if(timer && timer!=s_refresh_timer)return;
    if (!s_popup || !s_list || !s_follow_live || lv_obj_is_scrolling(s_list)) return;
    refresh_event_list();
}


static void clear_review_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) == s_clear_review)
        s_clear_review = s_clear_accept = s_clear_cancel = NULL;
}

static void close_clear_review(void)
{
    lv_obj_t *review = s_clear_review;
    s_clear_review = s_clear_accept = s_clear_cancel = NULL;
    if (review) lv_obj_delete(review);
}

static void history_deleted(lv_event_t *event)
{
    if(lv_event_get_target_obj(event)!=s_popup)return;
    if(s_refresh_timer)lv_timer_delete(s_refresh_timer);
    ++s_history_epoch;
    s_refresh_timer=NULL;s_popup=NULL;s_list=NULL;s_follow_button=NULL;
    s_clear_button=s_close_button=NULL;
    s_rendered_count=SIZE_MAX;s_rendered_sequence=0;s_follow_live=true;
    close_clear_review();
}

void ui_event_history_popup_close(void)
{
    if(s_popup)lv_obj_delete(s_popup);
}


static bool action_clicked(lv_event_t *event, lv_obj_t *button)
{
    return button && !lv_obj_has_state(button, LV_STATE_DISABLED) &&
        (!event || (lv_event_get_code(event) == LV_EVENT_CLICKED &&
            lv_event_get_target_obj(event) == button && lv_event_get_current_target_obj(event) == button));
}

static void close_cb(lv_event_t *event)
{
    if (action_clicked(event, s_close_button)) ui_event_history_popup_close();
}

static void clear_cancel_cb(lv_event_t *event)
{
    if (action_clicked(event, s_clear_cancel)) close_clear_review();
}

static void clear_accept_cb(lv_event_t *event)
{
    if (!s_popup || !s_list || !s_clear_review || !action_clicked(event, s_clear_accept)) return;
    uint32_t epoch = s_history_epoch;
    lv_obj_t *list = s_list;
    close_clear_review();
    if (!history_current(epoch, list)) return;
    operator_event_log_clear();
    if (history_current(epoch, list)) refresh_event_list();
}

static void clear_cb(lv_event_t *event)
{
    if (!s_popup || !s_list || !action_clicked(event, s_clear_button)) return;
    if (s_clear_review) { lv_obj_move_foreground(s_clear_review); return; }
    s_clear_review = ui_form_dialog("Clear event history?", 560, 290, UI_POPUP_DANGER);
    if (!s_clear_review) return;
    lv_obj_add_event_cb(s_clear_review, clear_review_deleted, LV_EVENT_DELETE, NULL);
    ui_form_divide_title(s_clear_review);
    ui_form_text(ui_form_body(s_clear_review), "All recorded operator events will be removed.",
        UI_FONT_BODY, UI_TEXT);
    s_clear_cancel = ui_form_action(s_clear_review, UI_BUTTON_CANCEL, "Cancel", clear_cancel_cb, NULL);
    s_clear_accept = ui_form_action(s_clear_review, UI_BUTTON_DANGER, "Clear", clear_accept_cb, NULL);
    lv_obj_add_event_cb(s_clear_cancel, history_field_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(s_clear_accept, history_field_deleted, LV_EVENT_DELETE, NULL);
    ui_form_finish(s_clear_review);
}

static void set_follow_live(bool follow)
{
    s_follow_live = follow;
    lv_obj_t *label = lv_obj_get_child(s_follow_button, 0);
    if (label) {
        lv_label_set_text(label, follow ? "Hold" : "Follow live");
        ui_text_fit_single_line(label, UI_FONT_BODY);
    }
    ui_button_set_filter_active(s_follow_button, !follow);
}

static void history_scroll_begin(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) == s_list && s_follow_live && s_follow_button &&
        s_refresh_timer && !s_rebuilding && !s_programmatic_scroll)
        set_follow_live(false);
}

static void follow_cb(lv_event_t *event)
{
    if (!s_popup || !s_list || s_clear_review || !action_clicked(event, s_follow_button)) return;
    if(!s_refresh_timer){
        refresh_event_list();
        return;
    }
    set_follow_live(!s_follow_live);
    if(s_follow_live) {
        uint32_t epoch=s_history_epoch;
        lv_obj_t *list=s_list;
        refresh_event_list();
        if(history_current(epoch,list) && s_rendered_count && s_rendered_count<=OPERATOR_EVENT_LOG_CAPACITY) {
            s_programmatic_scroll = true;
            lv_obj_scroll_to_view(lv_obj_get_child(s_list,-1),LV_ANIM_OFF);
            s_programmatic_scroll = false;
        }
    }
}
static void action_fit(lv_event_t *event)
{
    ui_form_action_fit(event);
}
static lv_obj_t *history_action(lv_obj_t *footer,ui_button_kind_t kind,const char *text,lv_event_cb_t cb)
{
    lv_obj_t *button=ui_button_create(footer,kind,text);
    if (!button) return NULL;
    lv_obj_set_size(button,148,48);lv_obj_set_style_min_width(button,148,0);lv_obj_set_flex_grow(button,1);
    lv_obj_add_event_cb(button,action_fit,LV_EVENT_SIZE_CHANGED,NULL);
    lv_obj_add_event_cb(button,cb,LV_EVENT_CLICKED,NULL);
    lv_obj_add_event_cb(button,history_field_deleted,LV_EVENT_DELETE,NULL);
    return button;
}
void ui_event_history_popup_show(void)
{
    if (s_popup && !s_list) ui_event_history_popup_close();
    if(s_popup){lv_obj_move_foreground(s_clear_review ? s_clear_review : s_popup);return;}
    int width=lv_display_get_horizontal_resolution(NULL)-32;
    int height=lv_display_get_vertical_resolution(NULL)-32;
    if(width>880)width=880;
    if(height>540)height=540;
    s_popup=ui_popup_create(lv_layer_top(),width,height,UI_POPUP_STANDARD);
    if(!s_popup)return;
    ++s_history_epoch;
    s_follow_live=true;
    lv_obj_add_event_cb(s_popup,history_deleted,LV_EVENT_DELETE,NULL);
    lv_obj_set_flex_flow(s_popup,LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(s_popup,16,0);lv_obj_set_style_pad_row(s_popup,12,0);
    lv_obj_t *title=lv_label_create(s_popup);
    lv_label_set_text(title,"Event history");lv_obj_set_width(title,LV_PCT(100));
    ui_apply_custom_label_style(title,UI_FONT_TITLE,UI_TEXT);
    lv_label_set_long_mode(title,LV_LABEL_LONG_DOT);
    ui_form_divide_title(s_popup);
    s_list=lv_obj_create(s_popup);lv_obj_add_event_cb(s_list,history_field_deleted,LV_EVENT_DELETE,NULL);lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list,LV_PCT(100),0);lv_obj_set_flex_grow(s_list,1);
    lv_obj_set_flex_flow(s_list,LV_FLEX_FLOW_COLUMN);lv_obj_set_style_pad_row(s_list,8,0);
    lv_obj_set_scroll_dir(s_list,LV_DIR_VER);lv_obj_set_scrollbar_mode(s_list,LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(s_list, history_scroll_begin, LV_EVENT_SCROLL_BEGIN, NULL);
    lv_obj_t *footer=lv_obj_create(s_popup);ui_responsive_column(footer);
    ui_apply_divider_border(footer,LV_BORDER_SIDE_TOP);lv_obj_set_style_pad_top(footer,8,0);
    lv_obj_set_flex_flow(footer,LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(footer,8,0);lv_obj_set_style_pad_row(footer,8,0);
    s_refresh_timer=lv_timer_create(refresh_timer_cb,500,NULL);
    s_follow_button=history_action(footer,UI_BUTTON_OUTLINED,s_refresh_timer?"Hold":"Refresh",follow_cb);
    ui_button_set_filter_active(s_follow_button,false);
    s_clear_button=history_action(footer,UI_BUTTON_DANGER,"Clear history",clear_cb);
    if(s_clear_button)lv_obj_set_style_min_width(s_clear_button,220,0);
    s_close_button=history_action(footer,UI_BUTTON_CLOSE,"Close",close_cb);
    uint32_t epoch=s_history_epoch;
    refresh_event_list();
    if(epoch!=s_history_epoch || !s_popup || !s_list)return;
    lv_obj_update_layout(s_popup);
    for(unsigned i=0;i<lv_obj_get_child_count(footer);i++)
        ui_text_fit_single_line(lv_obj_get_child(lv_obj_get_child(footer,i),0),UI_FONT_BODY);
    lv_obj_move_foreground(s_popup);
}
