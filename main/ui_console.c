#include "ui_selector_style.h"
#include "ui_console.h"
#include "ui_text.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "console_controller.h"
#include "console_filter.h"
#include "esp_heap_caps.h"
#include "lvgl.h"
#include "moonraker.h"
#include "ui_button.h"
#include "ui_widgets.h"
#include "ui_page_geometry.h"
#include "ui_popup.h"
#include "ui_form_dialog.h"
#include "ui_theme.h"
#include "ui_text_fit.h"
#include "ui_value_update.h"
#include "moonraker_config_controller.h"

static lv_obj_t *s_root = NULL;
static lv_obj_t *s_output = NULL;
static lv_obj_t *s_connection = NULL;
static lv_obj_t *s_follow_button = NULL;
static lv_obj_t *s_follow_label = NULL;
static lv_obj_t *s_command_popup = NULL;
static lv_obj_t *s_command_input = NULL;
static lv_timer_t *s_refresh_timer = NULL;
static ui_console_command_cb_t s_command_callback = NULL;
static uint32_t s_rendered_sequence = 0;
static size_t s_rendered_count = 0, s_visible_count = 0;
enum {
    CONSOLE_REFRESH_MS = 250,
    CONSOLE_LOAD_MS = 50,
    CONSOLE_LOAD_ROWS = 16,
    CONSOLE_LOAD_READS = 48,
};
static struct {
    size_t count, scanned, visible;
    uint32_t newest;
    bool pending, started, newest_first;
} s_load;
static size_t s_history_cursor = SIZE_MAX;
typedef struct {
    lv_obj_t *rows[CONSOLE_LOG_CAPACITY];
    lv_obj_t *empty;
} console_row_store_t;
static console_row_store_t *s_rows;
static bool console_rows_init(void)
{
    if (s_rows) return true;
    s_rows = heap_caps_calloc(1, sizeof(*s_rows), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_rows) s_rows = heap_caps_calloc(1, sizeof(*s_rows), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return s_rows != NULL;
}
static bool s_follow = true;
static lv_obj_t *s_header, *s_filters, *s_footer, *s_command_button;
static lv_obj_t *s_command_feedback;
static lv_obj_t *s_command_send, *s_command_keyboard, *s_command_actions;
static uint32_t s_command_owner, s_console_epoch;
static bool s_command_dispatching;
static lv_obj_t *s_search_keyboard;

static bool s_programmatic_scroll;
static uint32_t s_row_sequence[CONSOLE_LOG_CAPACITY];
static console_filter_kind_t s_filter = CONSOLE_FILTER_ALL;
static bool s_hide_temperatures;
static char s_query[64];
static lv_obj_t *s_filter_dropdown, *s_temperature_button, *s_temperature_label;
static lv_obj_t *s_search_label, *s_filter_count;
static lv_obj_t *s_search_popup, *s_search_input;
static void editor_field_deleted(lv_event_t *event)
{
    lv_obj_t *target=lv_event_get_target_obj(event);
    if(target==s_command_input){s_command_input=NULL;if(s_command_keyboard)lv_keyboard_set_textarea(s_command_keyboard,NULL);}
    else if(target==s_search_input){s_search_input=NULL;if(s_search_keyboard)lv_keyboard_set_textarea(s_search_keyboard,NULL);}
    else if(target==s_command_keyboard)s_command_keyboard=NULL;
    else if(target==s_search_keyboard)s_search_keyboard=NULL;
    else if(target==s_command_feedback)s_command_feedback=NULL;
    else if(target==s_command_send)s_command_send=NULL;
    else return;
    ++s_console_epoch;
}



static lv_color_t entry_color(console_entry_type_t type)
{
    switch (type) {
    case CONSOLE_ENTRY_COMMAND:
        return UI_ACCENT_CYAN;

    case CONSOLE_ENTRY_WARNING:
        return UI_WARN;

    case CONSOLE_ENTRY_ERROR:
        return UI_DANGER_BRIGHT;

    case CONSOLE_ENTRY_SYSTEM:
        return UI_TEXT_DIM;

    case CONSOLE_ENTRY_RESPONSE:
    default:
        return UI_TEXT_BRIGHT;
    }
}


static const char *entry_prefix(console_entry_type_t type)
{
    switch (type) {
    case CONSOLE_ENTRY_COMMAND:
        return ">";

    case CONSOLE_ENTRY_WARNING:
        return "!";

    case CONSOLE_ENTRY_ERROR:
        return "!!";

    case CONSOLE_ENTRY_SYSTEM:
        return "*";

    case CONSOLE_ENTRY_RESPONSE:
    default:
        return "<";
    }
}


static void format_entry_time(
    const console_entry_t *entry,
    char *output,
    size_t output_size)
{
    if (!entry || !output || output_size == 0) {
        return;
    }

    if (entry->timestamp >= 1700000000) {
        struct tm local_time = {0};
        localtime_r(
            &entry->timestamp,
            &local_time);
        strftime(
            output,
            output_size,
            "%H:%M:%S",
            &local_time);
        return;
    }

    uint32_t seconds = entry->uptime_seconds;
    snprintf(
        output,
        output_size,
        "+%02u:%02u:%02u",
        (unsigned)(seconds / 3600U),
        (unsigned)((seconds / 60U) % 60U),
        (unsigned)(seconds % 60U));
}


typedef struct {
    int32_t y, anchor_y;
    uint32_t anchor;
} console_scroll_t;

static console_scroll_t capture_scroll(size_t count)
{
    console_scroll_t scroll = { .y = lv_obj_get_scroll_y(s_output) };
    if (s_follow) return scroll;
    lv_area_t viewport;
    lv_obj_get_coords(s_output, &viewport);
    for (size_t i = 0; i < count; ++i) {
        lv_obj_t *row = s_rows->rows[i];
        if (!row || lv_obj_has_flag(row, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_area_t area;
        lv_obj_get_coords(row, &area);
        if (area.y2 >= viewport.y1) {
            scroll.anchor = s_row_sequence[i];
            scroll.anchor_y = area.y1;
            break;
        }
    }
    return scroll;
}

static void restore_scroll(console_scroll_t scroll, size_t visible)
{
    s_programmatic_scroll = true;
    lv_obj_update_layout(s_output);
    if (s_follow) {
        scroll.y = lv_obj_get_scroll_y(s_output) + lv_obj_get_scroll_bottom(s_output);
    } else if (scroll.anchor) {
        scroll.y = 0;
        for (size_t i = 0; i < visible; ++i) {
            if (s_row_sequence[i] != scroll.anchor) continue;
            lv_area_t area;
            lv_obj_get_coords(s_rows->rows[i], &area);
            scroll.y = lv_obj_get_scroll_y(s_output) + area.y1 - scroll.anchor_y;
            break;
        }
    }
    lv_obj_scroll_to_y(s_output, scroll.y, LV_ANIM_OFF);
    s_programmatic_scroll = false;
}

static lv_obj_t *write_row(lv_obj_t *label, const console_entry_t *entry)
{
    if (!label) {
        label = lv_label_create(s_output);
        lv_obj_set_width(label, LV_PCT(100));
        lv_obj_set_height(label, LV_SIZE_CONTENT);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    }
    char stamp[24], line[256];
    format_entry_time(entry, stamp, sizeof(stamp));
    snprintf(line, sizeof(line), "%s  %s  %s", stamp, entry_prefix(entry->type), entry->message);
    ui_value_set_text(label, line);
    ui_apply_custom_label_style(label, UI_FONT_CAPTION, entry_color(entry->type));
    return label;
}

static void show_history_count(size_t visible, size_t count)
{
    char text[40];
    snprintf(text, sizeof(text), "%u / %u", (unsigned)visible, (unsigned)count);
    ui_value_set_text(s_filter_count, text);
    if (!visible) {
        if (!s_rows->empty) {
            s_rows->empty = lv_label_create(s_output);
            lv_obj_set_width(s_rows->empty, LV_PCT(100));
            lv_label_set_long_mode(s_rows->empty, LV_LABEL_LONG_WRAP);
            ui_apply_custom_label_style(s_rows->empty, UI_FONT_BODY, UI_TEXT_DIM);
        }
        lv_obj_remove_flag(s_rows->empty, LV_OBJ_FLAG_HIDDEN);
        ui_value_set_text(s_rows->empty, count ?
            "No entries match. Tap Reset filters to see all entries." : "No console entries yet.");
    } else if (s_rows->empty) {
        lv_obj_add_flag(s_rows->empty, LV_OBJ_FLAG_HIDDEN);
    }
}

static void finish_initial_load(void)
{
    s_load.pending = false;
    if (s_refresh_timer) lv_timer_set_period(s_refresh_timer, CONSOLE_REFRESH_MS);
}

static void load_initial_rows(void)
{
    struct { lv_obj_t *row; uint32_t seq; } batch[CONSOLE_LOAD_ROWS];
    size_t added = 0;
    if (!s_load.started) {
        s_load.count = console_controller_window(&s_load.newest);
        if (s_load.count > CONSOLE_LOG_CAPACITY) s_load.count = CONSOLE_LOG_CAPACITY;
        s_load.started = true;
    }
    console_scroll_t scroll = capture_scroll(s_load.visible);
    for (size_t reads = 0; reads < CONSOLE_LOAD_READS &&
        added < CONSOLE_LOAD_ROWS && s_load.scanned < s_load.count; ++reads) {
        size_t i = s_load.scanned++;
        size_t offset = s_load.newest_first ? i : s_load.count - 1 - i;
        console_entry_t entry;
        if (!console_controller_get_sequence(console_sequence_at(s_load.newest, offset), &entry) ||
            !console_filter_matches(&entry, s_filter, s_query, s_hide_temperatures)) continue;
        lv_obj_t *row = write_row(NULL, &entry);
        if (s_load.newest_first) lv_obj_move_to_index(row, 0);
        batch[added].row = row;
        batch[added++].seq = entry.sequence;
    }

    size_t slot = s_load.visible;
    if (added && s_load.newest_first) {
        memmove(s_rows->rows + added, s_rows->rows, slot * sizeof(s_rows->rows[0]));
        memmove(s_row_sequence + added, s_row_sequence, slot * sizeof(s_row_sequence[0]));
        slot = 0;
    }
    for (size_t i = 0; i < added; ++i) {
        size_t from = s_load.newest_first ? added - 1 - i : i;
        s_rows->rows[slot + i] = batch[from].row;
        s_row_sequence[slot + i] = batch[from].seq;
    }
    s_load.visible += added;

    if (s_load.scanned == s_load.count) {
        s_rendered_count = s_load.count;
        s_rendered_sequence = s_load.newest;
        s_visible_count = s_load.visible;
        finish_initial_load();
        show_history_count(s_load.visible, s_load.count);
    }
    if (added || !s_load.pending) restore_scroll(scroll, s_load.visible);
}

static void rebuild_output(void)
{
    if (!s_output) return;
    console_scroll_t scroll = capture_scroll(s_load.pending ? s_load.visible : s_visible_count);
    finish_initial_load();
    uint32_t newest;
    size_t count = console_controller_window(&newest), visible = 0;
    if (count > CONSOLE_LOG_CAPACITY) count = CONSOLE_LOG_CAPACITY;
    s_rendered_count = count;
    s_rendered_sequence = newest;
    for (size_t i = 0; i < count && visible < CONSOLE_LOG_CAPACITY; ++i) {
        console_entry_t entry;
        if (!console_controller_get_sequence(console_sequence_at(newest, count - 1 - i), &entry) ||
            !console_filter_matches(&entry, s_filter, s_query, s_hide_temperatures)) continue;
        lv_obj_t *label = s_rows->rows[visible];
        if (!label || s_row_sequence[visible] != entry.sequence)
            s_rows->rows[visible] = label = write_row(label, &entry);
        if (lv_obj_get_index(label) != (int32_t)visible) lv_obj_move_to_index(label, (int32_t)visible);
        lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
        s_row_sequence[visible++] = entry.sequence;
    }
    for (size_t i = visible; i < CONSOLE_LOG_CAPACITY; ++i)
        if (s_rows->rows[i]) lv_obj_add_flag(s_rows->rows[i], LV_OBJ_FLAG_HIDDEN);
    s_visible_count = visible;
    show_history_count(visible, count);
    restore_scroll(scroll, visible);
}

/* Keep retired labels behind the visible rows so the next entries can reuse
 * them. A scroll anchor and retained rows keep their identity during a burst. */
static void retire_live_rows(size_t expired)
{
    lv_obj_t *retired[CONSOLE_LOAD_ROWS];
    for (size_t i = 0; i < expired; ++i) {
        retired[i] = s_rows->rows[i];
        lv_obj_add_flag(retired[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_to_index(retired[i], -1);
    }
    size_t remaining = s_visible_count - expired;
    memmove(s_rows->rows, s_rows->rows + expired, remaining * sizeof(s_rows->rows[0]));
    memmove(s_row_sequence, s_row_sequence + expired, remaining * sizeof(s_row_sequence[0]));
    memcpy(s_rows->rows + remaining, retired, expired * sizeof(retired[0]));
    memset(s_row_sequence + remaining, 0, expired * sizeof(s_row_sequence[0]));
    s_visible_count = remaining;
}

static void catch_up_live_output(size_t count, uint32_t newest)
{
    if (count > CONSOLE_LOG_CAPACITY) count = CONSOLE_LOG_CAPACITY;
    console_scroll_t scroll = capture_scroll(s_visible_count);
    size_t expired = 0;
    while (expired < CONSOLE_LOAD_ROWS && expired < s_visible_count &&
           (!count || console_sequence_distance(newest, s_row_sequence[expired]) >= count))
        ++expired;
    if (expired) retire_live_rows(expired);

    /* Resample the window each tick. Skip entries already evicted from the
     * ring, then consume the oldest unseen entries that are still retained. */
    size_t unseen = s_rendered_sequence && newest
        ? console_sequence_distance(newest, s_rendered_sequence) : count;
    if (unseen > count) unseen = count;
    size_t changed = expired;
    for (size_t reads = 0; reads < CONSOLE_LOAD_READS && unseen &&
         changed < CONSOLE_LOAD_ROWS && s_visible_count < CONSOLE_LOG_CAPACITY; ++reads) {
        uint32_t sequence = console_sequence_at(newest, --unseen);
        console_entry_t entry;
        s_rendered_sequence = sequence;
        if (!console_controller_get_sequence(sequence, &entry) ||
            !console_filter_matches(&entry, s_filter, s_query, s_hide_temperatures)) continue;
        size_t slot = s_visible_count++;
        lv_obj_t *label = write_row(s_rows->rows[slot], &entry);
        s_rows->rows[slot] = label;
        s_row_sequence[slot] = entry.sequence;
        if (lv_obj_get_index(label) != (int32_t)slot)
            lv_obj_move_to_index(label, (int32_t)slot);
        lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
        ++changed;
    }

    bool catching_up = unseen || (!count && s_visible_count);
    if (catching_up) {
        ui_value_set_text(s_filter_count, "Updating...");
        if (s_rows->empty) lv_obj_add_flag(s_rows->empty, LV_OBJ_FLAG_HIDDEN);
    } else {
        s_rendered_count = count;
        s_rendered_sequence = newest;
        show_history_count(s_visible_count, count);
    }
    if (s_refresh_timer)
        lv_timer_set_period(s_refresh_timer, catching_up ? CONSOLE_LOAD_MS : CONSOLE_REFRESH_MS);
    if (changed || !count) restore_scroll(scroll, s_visible_count);
}


static void update_connection(void)
{
    if(!s_connection)return;
    moonraker_state_t state;moonraker_state_snapshot(&state);
    /* Console stays usable over Moonraker for Klipper recovery commands. */
    bool live=state.moonraker_ok;
    const char *status = !s_refresh_timer ? "Live updates unavailable. Reopen Console." : !live ? "Offline" :
        !strcmp(state.printer_state, "shutdown") ? "Klipper shutdown" :
        !strcmp(state.printer_state, "error") ? "Klipper error" :
        !state.live_data_ok ? "Waiting for Klipper" : "Connected";
    const char *name=moonraker_config_active_profile_name();
    char caption[192];snprintf(caption,sizeof(caption),"%s | %s",name&&name[0]?name:"Active printer",ui_text(status));
    if(ui_value_set_text(s_connection,caption)){ui_text_fit_single_line(s_connection,UI_FONT_CAPTION);
    lv_label_set_long_mode(s_connection,LV_LABEL_LONG_CLIP);}
    ui_value_set_color(s_connection,!s_refresh_timer?UI_WARN:!live?UI_DANGER_BRIGHT:state.live_data_ok&&!strcmp(status,"Connected")?UI_OK_BRIGHT:UI_WARN,0);
    bool owner_ok=!s_command_popup || s_command_owner==moonraker_config_generation();
    bool command_available=s_refresh_timer && live;
    bool ready=command_available && owner_ok && s_command_input && !s_command_dispatching;
    if(s_command_feedback) {
        if(!owner_ok)ui_value_set_text(s_command_feedback,"Printer changed. Close and reopen this editor.");
        else if(!s_refresh_timer)ui_value_set_text(s_command_feedback,"Live updates unavailable. Reopen Console.");
        else if(!live)ui_value_set_text(s_command_feedback,"Printer offline. Reconnect before sending.");
        else if(!strcmp(lv_label_get_text(s_command_feedback),"Printer offline. Reconnect before sending."))ui_value_set_text(s_command_feedback,"Commands run immediately on this printer.");
        ui_value_set_color(s_command_feedback,ready&&!strcmp(lv_label_get_text(s_command_feedback),"Commands run immediately on this printer.")?UI_TEXT_DIM:UI_WARN,0);
    }
    if(s_command_button && lv_obj_has_state(s_command_button,LV_STATE_DISABLED)==command_available){if(command_available)lv_obj_remove_state(s_command_button,LV_STATE_DISABLED);else lv_obj_add_state(s_command_button,LV_STATE_DISABLED);}
    if(s_command_send && lv_obj_has_state(s_command_send,LV_STATE_DISABLED)==ready){if(ready)lv_obj_remove_state(s_command_send,LV_STATE_DISABLED);else lv_obj_add_state(s_command_send,LV_STATE_DISABLED);}
}

static void refresh_timer_cb(lv_timer_t *timer)
{
    if (!s_root || !s_output || (timer && timer != s_refresh_timer)) {
        return;
    }

    if (lv_obj_is_scrolling(s_output)) {
        update_connection();
        return;
    }

    if (s_load.pending) {
        load_initial_rows();
        update_connection();
        return;
    }

    uint32_t sequence;
    size_t count = console_controller_window(&sequence);

    if (count != s_rendered_count ||
        sequence != s_rendered_sequence) {
        catch_up_live_output(count, sequence);
    }

    update_connection();
}


static void update_follow_button(void)
{
    if (s_follow_label) {
        lv_label_set_text(
            s_follow_label,
            s_follow
                ? ui_text("Follow on")
                : ui_text("Follow off"));
    }

    if (s_follow_label) { ui_text_fit_single_line(s_follow_label,UI_FONT_BODY_LARGE);
    lv_label_set_long_mode(s_follow_label,LV_LABEL_LONG_CLIP); }
    if (s_follow_button) {
        ui_button_apply_kind(
            s_follow_button,
            s_follow
                ? UI_BUTTON_SUCCESS
                : UI_BUTTON_SECONDARY);
    }
}


static void follow_cb(lv_event_t *event)
{
    (void)event;
    if (!s_root || s_command_dispatching) return;
    s_follow = !s_follow;
    update_follow_button();
    if (s_load.pending) {
        if (s_follow) restore_scroll((console_scroll_t){0}, s_load.visible);
        return;
    }
    if (s_follow) {
        refresh_timer_cb(NULL);
        if (s_output) restore_scroll((console_scroll_t){0}, s_visible_count);
    }
}


static void clear_cb(lv_event_t *event)
{
    (void)event;
    if (!s_root || s_command_dispatching) return;
    console_controller_clear();
    rebuild_output();
}


static void close_search_popup(void)
{
    lv_obj_t *popup = s_search_popup;
    ++s_console_epoch;
    s_search_popup = s_search_input = s_search_keyboard = NULL;
    if (popup) lv_obj_delete(popup);
}

static void search_cancel_cb(lv_event_t *event) { (void)event; close_search_popup(); }
static void search_done_cb(lv_event_t *event)
{
    (void)event;
    if (!s_root || !s_search_popup || !s_search_input || s_command_dispatching) return;
    snprintf(s_query, sizeof(s_query), "%s", lv_textarea_get_text(s_search_input));
    uint32_t expected_epoch=s_console_epoch+1;
    close_search_popup();
    if(s_console_epoch!=expected_epoch || !s_root || !s_search_label)return;
    ui_button_set_filter_active(lv_obj_get_parent(s_search_label),s_query[0]!=0);
    ui_text_fit_single_line(s_search_label,UI_FONT_BODY_LARGE);
    lv_label_set_long_mode(s_search_label,LV_LABEL_LONG_CLIP);
    rebuild_output();
}

static void search_keyboard_cb(lv_event_t *event)
{
    if (!event) return;
    if (lv_event_get_code(event) == LV_EVENT_READY) search_done_cb(event);
    else if (lv_event_get_code(event) == LV_EVENT_CANCEL) search_cancel_cb(event);
}

static lv_obj_t *plain(lv_obj_t *parent, lv_flex_flow_t flow)
{
    lv_obj_t *obj=lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_width(obj,LV_PCT(100));
    lv_obj_set_height(obj,LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj,flow);
    lv_obj_set_style_pad_row(obj,8,0);
    lv_obj_set_style_pad_column(obj,8,0);
    lv_obj_remove_flag(obj,LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}
static lv_obj_t *editor_actions(lv_obj_t *popup)
{
    return lv_obj_get_child(popup,-1);
}
static lv_obj_t *console_action(lv_obj_t *parent,const char *text,ui_button_kind_t kind,int width,lv_event_cb_t cb)
{
    lv_obj_t *button=ui_button_create(parent,kind,text);
    lv_obj_set_size(button,width,48);
    lv_obj_t *popup=lv_obj_get_parent(parent);
    if(popup&&(popup==s_command_popup||popup==s_search_popup))lv_obj_set_flex_grow(button,1);
    lv_obj_add_event_cb(button,cb,LV_EVENT_CLICKED,NULL);
    lv_obj_t *label=lv_obj_get_child(button,0);
    ui_text_fit_single_line(label,UI_FONT_BODY_LARGE);
    lv_label_set_long_mode(label,LV_LABEL_LONG_CLIP);
    return button;
}
static lv_obj_t *editor_popup(const char *title)
{
    lv_obj_t *popup=ui_form_dialog(title,820,520,UI_POPUP_STANDARD);
    if(!popup)return NULL;
    lv_obj_set_style_pad_all(popup,12,0);lv_obj_set_style_pad_row(popup,8,0);
    ui_form_divide_title(popup);
    return popup;
}
static lv_obj_t *editor_input(lv_obj_t *popup,int max,const char *placeholder,const char *text)
{
    return ui_form_input(ui_form_body(popup),placeholder,text,false,max);
}
static lv_obj_t *editor_keyboard(lv_obj_t *popup,lv_obj_t *input,lv_event_cb_t cb)
{
    lv_obj_t *keyboard=ui_form_keyboard(popup,input,LV_KEYBOARD_MODE_TEXT_LOWER);
    if(keyboard)lv_obj_add_event_cb(keyboard,cb,LV_EVENT_ALL,NULL);
    return keyboard;
}
static void search_deleted(lv_event_t *e){if(lv_event_get_target_obj(e)==s_search_popup)++s_console_epoch;s_search_popup=s_search_input=s_search_keyboard=NULL;}
static void search_cb(lv_event_t *event)
{
    (void)event;if(!s_root || s_command_dispatching)return;
    if(s_search_popup){lv_obj_move_foreground(s_search_popup);
    return;}
    s_search_popup=editor_popup("Search console");if(!s_search_popup)return;
    lv_obj_add_event_cb(s_search_popup,search_deleted,LV_EVENT_DELETE,NULL);
    s_search_input=editor_input(s_search_popup,sizeof(s_query)-1,"Match message text",s_query);
    lv_obj_t *actions=editor_actions(s_search_popup);
    console_action(actions,"Cancel",UI_BUTTON_CANCEL,128,search_cancel_cb);console_action(actions,"Apply",UI_BUTTON_PRIMARY,128,search_done_cb);
    s_search_keyboard=editor_keyboard(s_search_popup,s_search_input,search_keyboard_cb);
    lv_obj_move_to_index(actions, -1);
    ui_form_finish(s_search_popup);
    lv_obj_add_event_cb(s_search_input,editor_field_deleted,LV_EVENT_DELETE,NULL);
    lv_obj_add_event_cb(s_search_keyboard,editor_field_deleted,LV_EVENT_DELETE,NULL);
}

static void filter_cb(lv_event_t *event)
{
    (void)event;
    if (!s_root || !s_filter_dropdown || s_command_dispatching) return;
    s_filter = (console_filter_kind_t)lv_dropdown_get_selected(s_filter_dropdown);
    rebuild_output();
}

static void update_temperature_button(void)
{
    if (!s_root || !s_temperature_label || !s_temperature_button) return;
    lv_label_set_text(s_temperature_label, s_hide_temperatures ? "Show temps" : "Hide temps");
    ui_button_apply_kind(s_temperature_button,UI_BUTTON_OUTLINED);
    ui_button_set_filter_active(s_temperature_button,s_hide_temperatures);
    ui_text_fit_single_line(s_temperature_label,UI_FONT_BODY_LARGE);
    lv_label_set_long_mode(s_temperature_label,LV_LABEL_LONG_CLIP);
}
static void temperature_cb(lv_event_t *event)
{
    (void)event;
    if (!s_root || s_command_dispatching) return;
    s_hide_temperatures = !s_hide_temperatures;
    update_temperature_button();
    rebuild_output();
}
static void reset_filters_cb(lv_event_t *event)
{
    (void)event;
    if (!s_root || !s_filter_dropdown || s_command_dispatching) return;
    close_search_popup();
    s_filter = CONSOLE_FILTER_ALL;
    s_hide_temperatures = false;
    s_query[0] = 0;
    lv_dropdown_set_selected(s_filter_dropdown, 0);
    update_temperature_button();
    ui_button_set_filter_active(lv_obj_get_parent(s_search_label),false);
    rebuild_output();
}

static void create_filters(void)
{
    s_filters=plain(s_root,LV_FLEX_FLOW_ROW_WRAP);
    s_filter_dropdown=lv_dropdown_create(s_filters);
    lv_obj_set_size(s_filter_dropdown,260,48);
    ui_selector_style(s_filter_dropdown,UI_FONT_CAPTION);
    lv_dropdown_set_options(s_filter_dropdown,"All entries\nErrors + warnings\nErrors\nWarnings\nCommands\nResponses\nSystem");
    lv_dropdown_set_selected(s_filter_dropdown,(uint32_t)s_filter);
    lv_obj_add_event_cb(s_filter_dropdown,filter_cb,LV_EVENT_VALUE_CHANGED,NULL);
    s_temperature_button=console_action(s_filters,"Hide temps",UI_BUTTON_OUTLINED,160,temperature_cb);
    s_temperature_label=lv_obj_get_child(s_temperature_button,0);update_temperature_button();
    lv_obj_t *search=console_action(s_filters,"Search",UI_BUTTON_OUTLINED,104,search_cb);
    s_search_label=lv_obj_get_child(search,0);
    ui_button_set_filter_active(search,s_query[0]!=0);
    console_action(s_filters,"Reset filters",UI_BUTTON_SECONDARY,144,reset_filters_cb);
}

static void retire_command(void)
{
    ++s_console_epoch;
    s_command_popup = s_command_input = s_command_send = s_command_keyboard = NULL;
    s_command_actions = s_command_feedback = NULL;
    s_command_owner = 0;
    s_history_cursor = SIZE_MAX;
}

static void close_command_popup(void)
{
    lv_obj_t *popup = s_command_popup;
    retire_command();
    if (popup) lv_obj_delete(popup);
}

static void close_command_cb(lv_event_t *event)
{
    (void)event;
    close_command_popup();
}


static void history_step(bool previous)
{
    if(!s_root || !s_command_popup || !s_command_input || s_command_dispatching ||
        s_command_owner!=moonraker_config_generation())return;
    uint32_t epoch=s_console_epoch,owner=s_command_owner;
    size_t count=console_controller_history_count();
    if(epoch!=s_console_epoch || owner!=moonraker_config_generation() || !s_command_input || !count)return;
    size_t cursor=s_history_cursor;
    char command[CONSOLE_COMMAND_MAX+1];
    bool got=false;
    if(previous){cursor=cursor==SIZE_MAX?0:cursor+1<count?cursor+1:cursor;got=console_controller_history_get(cursor,command,sizeof(command));}
    else if(cursor==SIZE_MAX)return;
    else if(cursor==0){cursor=SIZE_MAX;command[0]=0;got=true;}
    else {--cursor;got=console_controller_history_get(cursor,command,sizeof(command));}
    if(epoch!=s_console_epoch || owner!=moonraker_config_generation() || !s_command_input || !got)return;
    s_history_cursor=cursor;
    lv_textarea_set_text(s_command_input,command);
    lv_textarea_set_cursor_pos(s_command_input,LV_TEXTAREA_CURSOR_LAST);
}
static void history_prev_cb(lv_event_t *event){(void)event;history_step(true);}
static void history_next_cb(lv_event_t *event){(void)event;history_step(false);}


static void send_command_cb(lv_event_t *event)
{
    (void)event;

    if (!s_root || !s_command_popup || !s_command_input || s_command_dispatching) {
        return;
    }

    moonraker_state_t state;moonraker_state_snapshot(&state);
    if(!s_refresh_timer || s_command_owner!=moonraker_config_generation() || !state.moonraker_ok){
        update_connection();
    return;
    }
    const char *input =
        lv_textarea_get_text(s_command_input);

    while (input && (*input == ' ' || *input == '\t')) {
        ++input;
    }

    size_t length = input ? strlen(input) : 0;
    while (length && (input[length - 1] == ' ' || input[length - 1] == '\t' ||
                      input[length - 1] == '\r' || input[length - 1] == '\n')) {
        --length;
    }

    if (!length || length > CONSOLE_COMMAND_MAX) {
        char limit[72];
        snprintf(limit, sizeof(limit), "Command is too long. Limit: %u bytes.",
                 (unsigned)CONSOLE_COMMAND_MAX);
        ui_value_set_text(s_command_feedback, length ? limit : "Enter a command before sending.");
        ui_value_set_color(s_command_feedback, UI_WARN, 0);
        if (s_command_feedback) lv_obj_scroll_to_view(s_command_feedback, LV_ANIM_OFF);
        return;
    }

    char command[CONSOLE_COMMAND_MAX + 1];
    memcpy(command, input, length);
    command[length] = 0;

    uint32_t epoch = s_console_epoch, owner = s_command_owner;
    lv_obj_t *popup = s_command_popup;
    ui_console_command_cb_t send=s_command_callback;
    s_command_dispatching = true;
    console_controller_add_command(command);
    if(s_console_epoch!=epoch || !s_root || s_command_popup!=popup || owner!=moonraker_config_generation()){s_command_dispatching=false;return;}

    bool sent = send && send(command);
    if(!sent && s_console_epoch==epoch && s_command_popup==popup && owner==moonraker_config_generation())
        console_controller_add(CONSOLE_ENTRY_ERROR,"Command was not accepted by Moonraker.");
    s_command_dispatching = false;
    if(s_console_epoch!=epoch || !s_root || s_command_popup!=popup || owner!=moonraker_config_generation())return;

    if(sent){uint32_t expected_epoch=s_console_epoch+1;close_command_popup();if(s_console_epoch!=expected_epoch || !s_root || owner!=moonraker_config_generation())return;}
    else {
        ui_value_set_text(s_command_feedback,"Send failed. Input preserved; check the connection.");
        ui_value_set_color(s_command_feedback,UI_WARN,0);
        if(s_command_feedback)lv_obj_scroll_to_view(s_command_feedback,LV_ANIM_OFF);
    }
    refresh_timer_cb(NULL);
}


static void keyboard_event_cb(lv_event_t *event)
{
    if (!event) return;
    lv_event_code_t code =
        lv_event_get_code(event);

    if (code == LV_EVENT_READY) {
        send_command_cb(event);
    } else if (code == LV_EVENT_CANCEL) {
        close_command_popup();
    }
}


static void command_deleted(lv_event_t *e)
{
    if (lv_event_get_target_obj(e) == s_command_popup) retire_command();
}
static void command_value_changed(lv_event_t *event)
{
    if(!event||s_command_dispatching||!s_command_popup||!s_command_input||
       lv_event_get_code(event)!=LV_EVENT_VALUE_CHANGED||
       lv_event_get_target_obj(event)!=s_command_input||
       lv_event_get_current_target_obj(event)!=s_command_input)return;
    ui_popup_focus_input(s_command_input);
}

static void open_command_cb(lv_event_t *event)
{
    (void)event;if(!s_root || !s_refresh_timer || s_command_dispatching)return;
    if(s_command_popup){lv_obj_move_foreground(s_command_popup);
    return;}
    moonraker_state_t state;moonraker_state_snapshot(&state);if(!state.moonraker_ok){update_connection();
    return;}
    s_command_owner=moonraker_config_generation();
    s_history_cursor=SIZE_MAX;
    s_command_popup=editor_popup("Send command");if(!s_command_popup)return;
    lv_obj_add_event_cb(s_command_popup,command_deleted,LV_EVENT_DELETE,NULL);
    /* Let the send handler reject oversized input without clipping a paste. */
    s_command_input=editor_input(s_command_popup,0,"G-code or macro, for example: STATUS","");
    lv_obj_add_event_cb(s_command_input,command_value_changed,LV_EVENT_VALUE_CHANGED,NULL);
    s_command_actions=editor_actions(s_command_popup);
    console_action(s_command_actions,"Close",UI_BUTTON_CLOSE,96,close_command_cb);
    console_action(s_command_actions,"Previous",UI_BUTTON_SECONDARY,96,history_prev_cb);
    console_action(s_command_actions,"Next",UI_BUTTON_SECONDARY,96,history_next_cb);
    s_command_send=console_action(s_command_actions,"Send",UI_BUTTON_PRIMARY,96,send_command_cb);
    s_command_feedback=lv_label_create(ui_form_body(s_command_popup));
    lv_obj_set_width(s_command_feedback,LV_PCT(100));
    lv_obj_set_height(s_command_feedback,2*UI_FONT_CAPTION->line_height);
    lv_label_set_long_mode(s_command_feedback,LV_LABEL_LONG_WRAP);
    ui_apply_custom_label_style(s_command_feedback,UI_FONT_CAPTION,UI_TEXT_DIM);
    lv_label_set_text(s_command_feedback,"Commands run immediately on this printer.");
    s_command_keyboard=editor_keyboard(s_command_popup,s_command_input,keyboard_event_cb);
    lv_obj_move_to_index(s_command_actions, -1);
    ui_form_finish(s_command_popup);
    lv_obj_t *fields[]={s_command_input,s_command_feedback,s_command_send,s_command_keyboard};
    for(size_t i=0;i<4;i++)if(fields[i])lv_obj_add_event_cb(fields[i],editor_field_deleted,LV_EVENT_DELETE,NULL);
    update_connection();
}
static void history_scroll(lv_event_t *e)
{
    if(!s_programmatic_scroll && s_follow && lv_event_get_code(e)==LV_EVENT_SCROLL_BEGIN){s_follow=false;update_follow_button();}
}
static void console_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) != s_root) return;
    s_root = NULL;
    ui_console_hide();
}

void ui_console_show(ui_console_command_cb_t command_callback)
{
    if (s_command_dispatching) return;
    if(!console_rows_init())return;
    s_command_callback=command_callback;
    if (s_root) {
        if (!s_refresh_timer) rebuild_output();
        update_connection();
        lv_obj_move_foreground(s_root);
        return;
    }
    s_root=lv_obj_create(lv_screen_active());
    lv_obj_add_event_cb(s_root,console_deleted,LV_EVENT_DELETE,NULL);
    ui_apply_root_style(s_root);
    int sw=lv_display_get_horizontal_resolution(NULL),sh=lv_display_get_vertical_resolution(NULL);
    int x=ui_theme_is_studio()?24:UI_PAGE_ROOT_X,y=ui_theme_is_studio()?80:UI_PAGE_ROOT_Y;
    if(sw<1024)x=16;
    int w=ui_theme_is_studio()?976:UI_PAGE_ROOT_WIDTH,h=ui_theme_is_studio()?424:UI_PAGE_ROOT_HEIGHT;
    if(w>sw-x-16)w=sw-x-16;
    if(h>sh-y-8)h=sh-y-8;
    lv_obj_set_pos(s_root,x,y);
    lv_obj_set_size(s_root,w,h);
    lv_obj_set_flex_flow(s_root,LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(s_root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(s_root,ui_theme_is_studio()?0:12,0);
    lv_obj_set_style_pad_row(s_root,8,0);
    s_header=plain(s_root,LV_FLEX_FLOW_ROW);
    lv_obj_t *title=lv_label_create(s_header);
    lv_label_set_text(title,"Console");
    ui_apply_text_title(title);
    ui_value_set_color(title,UI_TEXT,0);
    lv_obj_set_flex_grow(title,1);
    s_filter_count=lv_label_create(s_header);
    lv_obj_set_width(s_filter_count,100);
    ui_apply_custom_label_style(s_filter_count,UI_FONT_CAPTION,UI_TEXT_DIM);
    lv_obj_set_style_text_align(s_filter_count,LV_TEXT_ALIGN_RIGHT,0);
    s_connection=lv_label_create(s_root);
    lv_obj_set_width(s_connection,LV_PCT(100));
    lv_label_set_long_mode(s_connection,LV_LABEL_LONG_CLIP);
    ui_apply_custom_label_style(s_connection,UI_FONT_CAPTION,UI_TEXT_DIM);
    create_filters();
    s_output=lv_obj_create(s_root);
    if(ui_theme_is_studio()) {
        ui_apply_scroll_surface(s_output);
        ui_apply_divider_border(s_output,LV_BORDER_SIDE_TOP|LV_BORDER_SIDE_BOTTOM);
    } else ui_apply_card_style(s_output);
    lv_obj_set_width(s_output,LV_PCT(100));
    lv_obj_set_height(s_output,0);
    lv_obj_set_flex_grow(s_output,1);
    lv_obj_set_flex_flow(s_output,LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(s_output,10,0);
    lv_obj_set_style_pad_row(s_output,8,0);
    lv_obj_set_scroll_dir(s_output,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_output,LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(s_output,history_scroll,LV_EVENT_SCROLL_BEGIN,NULL);
    s_footer=plain(s_root,LV_FLEX_FLOW_ROW_WRAP);
    s_command_button=console_action(s_footer,"Command",UI_BUTTON_PRIMARY,136,open_command_cb);
    s_follow_button=console_action(s_footer,s_follow?"Follow on":"Follow off",UI_BUTTON_SUCCESS,136,follow_cb);
    s_follow_label=lv_obj_get_child(s_follow_button,0);
    console_action(s_footer,"Clear",UI_BUTTON_DANGER,96,clear_cb);
    update_follow_button();
    s_refresh_timer = lv_timer_create(refresh_timer_cb, CONSOLE_LOAD_MS, NULL);
    if (s_refresh_timer) {
        /* Let the shell and Console controls render before building history rows. */
        s_load.newest_first = s_follow;
        s_load.pending = true;
        ui_value_set_text(s_filter_count, "Loading...");
    } else {
        rebuild_output();
    }
    update_connection();
}


void ui_console_hide(void)
{
    ++s_console_epoch;
    lv_obj_t *root = s_root;
    lv_timer_t *timer = s_refresh_timer;
    s_refresh_timer = NULL;
    s_root = s_output = s_connection = NULL;
    s_follow_button = s_follow_label = NULL;
    s_filter_dropdown = s_temperature_button = s_temperature_label = NULL;
    s_search_label = s_filter_count = NULL;
    s_header = s_filters = s_footer = s_command_button = NULL;
    if (s_rows) memset(s_rows, 0, sizeof(*s_rows));
    memset(s_row_sequence, 0, sizeof(s_row_sequence));
    s_command_callback = NULL;
    s_rendered_sequence = 0;
    s_rendered_count = s_visible_count = 0;
    memset(&s_load, 0, sizeof(s_load));
    close_command_popup();
    close_search_popup();
    if (timer) lv_timer_delete(timer);
    if (root) lv_obj_delete(root);
}
