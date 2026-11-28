#include "ui_widgets.h"
#include "ui_selector_style.h"
#include "ui_motion_diagnostics.h"
#include "ui_calibration_layout.h"
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "motion_diagnostics_controller.h"
#include "moonraker.h"
#include "moonraker_config_controller.h"
#include "ui_button.h"
#include "ui_popup.h"
#include "ui_theme.h"
#include "ui_toast.h"
#include "ui_value_update.h"
#include "ui_text_fit.h"
#include "ui_form_dialog.h"
#include "printer_connection_policy.h"

typedef enum { VIEW_LIMITS, VIEW_DISTANCE, VIEW_DRIVERS } motion_view_t;
typedef struct {
    lv_obj_t *popup, *body, *driver_selector, *status;
    lv_obj_t *limits[4];
    lv_obj_t *mode, *pitch, *count, *pitch_label, *count_label, *result, *reference;
    lv_obj_t *editor, *editor_value, *editor_target, *editor_feedback;
    lv_obj_t *editor_keyboard, *editor_done, *editor_cancel, *calculate, *close;
    lv_timer_t *timer;
    uint32_t owner;
    motion_view_t view;
    size_t selector_count;
    char selector_names[MOTION_DRIVER_MAX][MOTION_DRIVER_NAME_MAX];
    motion_diagnostics_snapshot_t snapshot;
    char text[1200];
} motion_ui_state_t;

static motion_ui_state_t *s;
static uint32_t s_epoch, s_card_owner;
static lv_obj_t *s_card, *s_actions[3];

static bool init(void)
{
    if (s) return true;
    s = heap_caps_calloc(1, sizeof(*s), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s) s = heap_caps_calloc(1, sizeof(*s), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return s != NULL;
}

static void label_text(lv_obj_t *label, const char *text)
{
    ui_value_set_text(label, text);
}

static void close_editor(void)
{
    if (!s) return;
    ++s_epoch;
    lv_obj_t *editor = s->editor;
    s->editor = s->editor_value = s->editor_target = s->editor_feedback = NULL;
    s->editor_keyboard = s->editor_done = s->editor_cancel = NULL;
    if (editor) lv_obj_delete(editor);
}

static void editor_deleted(lv_event_t *event)
{
    if (s && lv_event_get_target_obj(event) == s->editor) {
        ++s_epoch;
        s->editor = s->editor_value = s->editor_target = s->editor_feedback = NULL;
        s->editor_keyboard = s->editor_done = s->editor_cancel = NULL;
    }
}

static void retire_popup(lv_obj_t **editor, lv_timer_t **timer)
{
    ++s_epoch;
    *editor = s->editor;
    *timer = s->timer;
    /* Keep the permanent allocation, retire every reference before deletion. */
    memset(s, 0, sizeof(*s));
}

static void popup_deleted(lv_event_t *event)
{
    if (!s || lv_event_get_target_obj(event) != s->popup) return;
    lv_obj_t *editor;
    lv_timer_t *timer;
    retire_popup(&editor, &timer);
    if (timer) lv_timer_delete(timer);
    if (editor) lv_obj_delete(editor);
}

static void close_popup(void)
{
    if (!s) return;
    lv_obj_t *popup = s->popup, *editor;
    lv_timer_t *timer;
    retire_popup(&editor, &timer);
    if (timer) lv_timer_delete(timer);
    if (editor) lv_obj_delete(editor);
    if (popup) lv_obj_delete(popup);
}
static void field_deleted(lv_event_t *event)
{
    if (!s) return;
    lv_obj_t *target = lv_event_get_target_obj(event);
    lv_obj_t **refs[] = {&s->body,&s->driver_selector,&s->status,&s->mode,&s->pitch,&s->count,
        &s->pitch_label,&s->count_label,&s->result,&s->reference,&s->editor_value,&s->editor_feedback,
        &s->editor_keyboard,&s->editor_done,&s->editor_cancel,&s->calculate,&s->close,
        &s->limits[0],&s->limits[1],&s->limits[2],&s->limits[3]};
    bool editor_value_deleted = target == s->editor_value;
    bool retired = false;
    for (size_t i = 0; i < sizeof(refs)/sizeof(refs[0]); ++i)
        if (*refs[i] == target) { *refs[i] = NULL; retired = true; }
    if (retired) ++s_epoch;
    if (s->editor_target == target) close_editor();
    else if (editor_value_deleted && s->editor_keyboard)
        lv_keyboard_set_textarea(s->editor_keyboard, NULL);
}
static void watch_fields(void)
{
    lv_obj_t *refs[] = {s->body,s->driver_selector,s->status,s->mode,s->pitch,s->count,
        s->pitch_label,s->count_label,s->result,s->reference,s->editor_value,s->editor_feedback,
        s->calculate,s->close,s->limits[0],s->limits[1],s->limits[2],s->limits[3]};
    for (size_t i = 0; i < sizeof(refs)/sizeof(refs[0]); ++i)
        if (refs[i]) lv_obj_add_event_cb(refs[i], field_deleted, LV_EVENT_DELETE, NULL);
}
static void card_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) != s_card) return;
    s_card = NULL; memset(s_actions, 0, sizeof(s_actions)); close_popup();
}
static void action_deleted(lv_event_t *event)
{
    for (size_t i=0;i<3;++i) if (s_actions[i]==lv_event_get_target_obj(event)) s_actions[i]=NULL;
}
static bool widget_event(lv_event_t *event, lv_obj_t *widget, lv_event_code_t code)
{
    return widget && !lv_obj_has_state(widget, LV_STATE_DISABLED) &&
        (!event || (lv_event_get_code(event) == code &&
         lv_event_get_target_obj(event) == widget &&
         lv_event_get_current_target_obj(event) == widget));
}
static bool action_owned(lv_event_t *event, size_t index)
{
    return event && s_card && s_card_owner == moonraker_config_generation() &&
        widget_event(event, s_actions[index], LV_EVENT_CLICKED);
}
static void close_cb(lv_event_t *event)
{
    if (s && widget_event(event, s->close, LV_EVENT_CLICKED)) close_popup();
}
static void refresh(lv_timer_t *timer);

static bool owns_printer(void)
{
    return s && s->popup && s->owner == moonraker_config_generation();
}

static void calculate_cb(lv_event_t *event)
{
    if (!s || !widget_event(event, s->calculate, LV_EVENT_CLICKED) || s->editor ||
        !s->popup || s->view != VIEW_DISTANCE || !s->pitch || !s->count || !s->result) return;
    if (!owns_printer()) {
        label_text(s->result, "Printer changed. Close and reopen the calculator.");
        return;
    }
    double result;
    const char *error;
    if (!motion_axis_distance_calculate(lv_textarea_get_text(s->pitch),
            lv_textarea_get_text(s->count), &result, &error)) {
        label_text(s->result, error);
        ui_apply_label_warning(s->result);
        return;
    }
    snprintf(s->text, sizeof(s->text), "rotation_distance: %.6f mm\nNo printer settings have been changed.", result);
    label_text(s->result, s->text);
    ui_apply_label_success(s->result);
}

static void mode_cb(lv_event_t *event)
{
    if (!s || !widget_event(event, s->mode, LV_EVENT_VALUE_CHANGED)) return;
    if (!owns_printer() || s->view != VIEW_DISTANCE || !s->mode || !s->pitch || !s->count || !s->result) return;
    uint32_t expected_epoch = s_epoch + 1;
    close_editor();
    if (s_epoch != expected_epoch || !owns_printer() || !s->mode || !s->pitch || !s->count || !s->result) return;
    bool screw = lv_dropdown_get_selected(s->mode) == 1;
    label_text(s->pitch_label, screw ? "Thread pitch (mm)" : "Belt pitch (mm)");
    label_text(s->count_label, screw ? "Thread starts" : "Pulley teeth");
    lv_textarea_set_text(s->pitch, "2");
    if (s_epoch != expected_epoch || !owns_printer()) return;
    lv_textarea_set_text(s->count, screw ? "4" : "20");
    if (s_epoch != expected_epoch || !owns_printer()) return;
    label_text(s->result, "Enter the hardware measurements, then Calculate.");
    ui_apply_label_primary(s->result);
}

static void editor_done_cb(lv_event_t *event)
{
    if (!s || !s->editor || !s->editor_target || !s->editor_value ||
        (!widget_event(event, s->editor_done, LV_EVENT_CLICKED) &&
         !(widget_event(event, s->editor_keyboard, LV_EVENT_READY) &&
           lv_keyboard_get_textarea(s->editor_keyboard) == s->editor_value))) return;
    if(!owns_printer()) {
        label_text(s->editor_feedback,"Printer changed. Cancel and reopen the calculator.");return;
    }
    const char *value=lv_textarea_get_text(s->editor_value),*error=NULL;double result;
    bool valid=s->editor_target==s->pitch ? motion_axis_distance_calculate(value,"1",&result,&error) :
        motion_axis_distance_calculate("1",value,&result,&error);
    if(!valid) {
        label_text(s->editor_feedback,error);
        ui_popup_focus_input(s->editor_value);return;
    }
    uint32_t epoch = s_epoch;
    char measurement[19];
    snprintf(measurement, sizeof(measurement), "%s", value);
    lv_textarea_set_text(s->editor_target, measurement);
    if (s_epoch != epoch || !owns_printer()) return;
    uint32_t expected_epoch = s_epoch + 1;
    close_editor();
    if (s_epoch != expected_epoch || !owns_printer() || !s->result) return;
    label_text(s->result, "Values changed. Tap Calculate for a new result.");
    ui_apply_label_primary(s->result);
}
static void editor_cancel_cb(lv_event_t *event)
{
    if (s && s->editor && (widget_event(event, s->editor_cancel, LV_EVENT_CLICKED) ||
        widget_event(event, s->editor_keyboard, LV_EVENT_CANCEL))) close_editor();
}
static int32_t popup_width(int32_t preferred)
{
    int32_t available = lv_display_get_horizontal_resolution(NULL) - 32;
    return available < preferred ? available : preferred;
}
static int32_t popup_height(int32_t preferred)
{
    int32_t available = lv_display_get_vertical_resolution(NULL) - 32;
    return available < preferred ? available : preferred;
}
static lv_obj_t *layout_body(lv_obj_t *popup, const char *title)
{
    lv_obj_set_flex_flow(popup, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(popup, UI_PAD_POPUP, 0);
    lv_obj_set_style_pad_row(popup, UI_GAP_ROW, 0);
    lv_obj_t *label = lv_label_create(popup);
    lv_label_set_text(label, title);
    ui_apply_custom_label_style(label, UI_FONT_TITLE, UI_TEXT_BRIGHT);
    lv_obj_set_width(label, LV_PCT(100));
    ui_form_divide_title(popup);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_t *body = lv_obj_create(popup);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, LV_PCT(100), 0);
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, UI_GAP_ROW, 0);
    lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    return body;
}
static lv_obj_t *layout_label(lv_obj_t *parent, const char *text, bool caption)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    ui_apply_custom_label_style(label, caption ? UI_FONT_CAPTION : UI_FONT_BODY,
        caption ? UI_TEXT_MUTED : UI_TEXT);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(label, 4, 0);
    return label;
}
static lv_obj_t *layout_footer(lv_obj_t *popup)
{
    lv_obj_t *footer = lv_obj_create(popup);
    lv_obj_remove_style_all(footer);
    lv_obj_set_size(footer, LV_PCT(100), LV_SIZE_CONTENT);
    ui_apply_divider_border(footer, LV_BORDER_SIDE_TOP);
    lv_obj_set_style_pad_top(footer, 8, 0);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(footer, UI_GAP_ROW, 0);
    return footer;
}
static const int32_t layout_columns[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
static const int32_t layout_rows[] = {LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
static lv_obj_t *layout_pair(lv_obj_t *parent)
{
    lv_obj_t *pair = lv_obj_create(parent);
    lv_obj_remove_style_all(pair);
    lv_obj_set_size(pair, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_grid_dsc_array(pair, layout_columns, layout_rows);
    lv_obj_set_style_pad_column(pair, UI_GAP_CARD, 0);
    return pair;
}
static void layout_cell(lv_obj_t *object, unsigned column)
{
    lv_obj_set_grid_cell(object, LV_GRID_ALIGN_STRETCH, column, 1, LV_GRID_ALIGN_START, 0, 1);
}
static void field_cb(lv_event_t *event)
{
    if (!event || !owns_printer() || s->view != VIEW_DISTANCE) return;
    lv_obj_t *target = lv_event_get_target_obj(event);
    if ((target != s->pitch && target != s->count) ||
        !widget_event(event, target, LV_EVENT_CLICKED)) return;
    if (s->editor) { lv_obj_move_foreground(s->editor); return; }
    s->editor_target = target;
    s->editor = ui_form_dialog("Edit measurement", 640, 480, UI_POPUP_STANDARD);
    if (!s->editor) { s->editor_target = NULL; return; }
    lv_obj_add_event_cb(s->editor, editor_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *measurement_label=target==s->pitch?s->pitch_label:s->count_label;
    const char *measurement=measurement_label?lv_label_get_text(measurement_label):"Measurement";
    ui_form_text(ui_form_body(s->editor),measurement,UI_FONT_CAPTION,UI_TEXT_DIM);
    s->editor_value = ui_form_input(ui_form_body(s->editor),measurement,
        lv_textarea_get_text(target), false, 18);
    lv_textarea_set_accepted_chars(s->editor_value, target == s->count ? "0123456789" : "0123456789.");
    s->editor_feedback = ui_form_text(ui_form_body(s->editor), "", UI_FONT_CAPTION, UI_TEXT_DIM);
    lv_obj_add_event_cb(s->editor_value, field_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(s->editor_feedback, field_deleted, LV_EVENT_DELETE, NULL);
    s->editor_keyboard = ui_form_keyboard(s->editor, s->editor_value, LV_KEYBOARD_MODE_NUMBER);
    s->editor_cancel = ui_form_action(s->editor, UI_BUTTON_SECONDARY, "Cancel", editor_cancel_cb, NULL);
    s->editor_done = ui_form_action(s->editor, UI_BUTTON_PRIMARY, "Done", editor_done_cb, NULL);
    ui_popup_keyboard_actions(s->editor_keyboard, editor_done_cb, editor_cancel_cb);
    lv_obj_t *actions[] = {s->editor_keyboard, s->editor_cancel, s->editor_done};
    for (size_t i = 0; i < sizeof(actions)/sizeof(actions[0]); ++i)
        if (actions[i]) lv_obj_add_event_cb(actions[i], field_deleted, LV_EVENT_DELETE, NULL);
    ui_form_finish(s->editor);
}

static void format_value(char *out, size_t size, bool valid, double value, const char *unit)
{
    if (valid) snprintf(out, size, "%.2f %s", value, unit);
    else snprintf(out, size, "Not reported");
}

/* Compare the live widget so newly-created selectors and discovery transitions
 * populate correctly without a second cached options store. */
static void set_driver_options(const char *options)
{
    if (strcmp(lv_dropdown_get_options(s->driver_selector), options))
        lv_dropdown_set_options(s->driver_selector, options);
}

static void limit_fit(lv_event_t *event)
{
    ui_text_fit_single_line(lv_event_get_target_obj(event), UI_FONT_BODY);
}

static void render_limits(bool live, const char *status_override)
{
    static const char *units[] = {"mm/s", "mm/s^2", "mm/s", "%"};
    for (size_t i = 0; i < 4; ++i) {
        char value[64];
        format_value(value, sizeof(value), live && s->snapshot.limit_valid[i],
            s->snapshot.limits[i] * (i == 3 ? 100 : 1), units[i]);
        label_text(s->limits[i], value);
        ui_text_fit_single_line(s->limits[i], UI_FONT_BODY);
    }
    label_text(s->status, status_override ? status_override : live ? "Current runtime limits" : "Live limits unavailable");
    if (live) ui_value_set_color(s->status, UI_TEXT_BRIGHT, 0); else ui_value_set_color(s->status, UI_TEXT_DIM, 0);
}

static void driver_selected_cb(lv_event_t *event)
{
    if (owns_printer() && s->view == VIEW_DRIVERS &&
        widget_event(event, s->driver_selector, LV_EVENT_VALUE_CHANGED)) refresh(NULL);
}

static void render_drivers(bool live, const char *status_override)
{
    if (!s->driver_selector || !s->body || !s->status) return;
    uint32_t epoch = s_epoch;
    if (!live) {
        if (lv_dropdown_is_open(s->driver_selector)) lv_dropdown_close(s->driver_selector);
        if (s_epoch != epoch) return;
        lv_obj_add_state(s->driver_selector, LV_STATE_DISABLED);
        label_text(s->status, status_override ? status_override : "Live driver data unavailable");
        ui_value_set_color(s->status, UI_TEXT_DIM, 0);
        label_text(s->body, "The printer is offline or not ready.\nWaiting for fresh driver readings...");
        return;
    }
    bool rebuild = s->selector_count != s->snapshot.driver_count;
    for (size_t i = 0; !rebuild && i < s->selector_count; ++i)
        rebuild = strcmp(s->selector_names[i], s->snapshot.drivers[i].name) != 0;
    if (rebuild) {
        if (lv_dropdown_is_open(s->driver_selector)) lv_dropdown_close(s->driver_selector);
        if (s_epoch != epoch || !owns_printer()) return;
        size_t selected = lv_dropdown_get_selected(s->driver_selector);
        char previous[MOTION_DRIVER_NAME_MAX] = "";
        if (selected < s->selector_count) snprintf(previous, sizeof(previous), "%s", s->selector_names[selected]);
        char options[MOTION_DRIVER_MAX * (MOTION_DRIVER_NAME_MAX + 1)];
        size_t used = 0, restore = 0;
        options[0] = 0;
        for (size_t i = 0; i < s->snapshot.driver_count; ++i) {
            const char *name = s->snapshot.drivers[i].name;
            /* Fixed-size name arrays share the UI state; use an overlap-safe copy. */
            memmove(s->selector_names[i], name, sizeof(s->selector_names[i]));
            s->selector_names[i][sizeof(s->selector_names[i]) - 1] = '\0';
            if (!strcmp(previous, name)) restore = i;
            int written = snprintf(options + used, sizeof(options) - used, "%s%s", i ? "\n" : "", name);
            if (written > 0 && (size_t)written < sizeof(options) - used) used += (size_t)written;
        }
        s->selector_count = s->snapshot.driver_count;
        set_driver_options(options[0] ? options : "No TMC drivers reported");
        lv_dropdown_set_selected(s->driver_selector, (uint32_t)restore);
    }
    if (!s->snapshot.driver_count) {
        set_driver_options(s->snapshot.discovered ? "No TMC drivers reported" : "Waiting for drivers...");
        lv_obj_add_state(s->driver_selector, LV_STATE_DISABLED);
        label_text(s->status, !s->snapshot.discovered ? "Waiting for driver discovery" :
            s->snapshot.drivers_truncated ? "No usable TMC driver names reported" : "No TMC drivers detected");
        ui_value_set_color(s->status, UI_TEXT_DIM, 0);
        label_text(s->body, "TMC diagnostics require drivers exposed by Klipper over UART or SPI.\nStandalone drivers do not report this data.");
        return;
    }
    lv_obj_remove_state(s->driver_selector, LV_STATE_DISABLED);
    size_t selected = lv_dropdown_get_selected(s->driver_selector);
    if (selected >= s->snapshot.driver_count) return;
    const motion_driver_snapshot_t *driver = &s->snapshot.drivers[selected];
    char run[48], hold[48], temperature[64];
    format_value(run, sizeof(run), driver->run_valid, driver->run_current, "A RMS");
    format_value(hold, sizeof(hold), driver->hold_valid, driver->hold_current, "A RMS");
    format_value(temperature, sizeof(temperature), driver->temperature_valid, driver->temperature, "C");
    const char *status = !driver->status_valid ? "No driver status sample" :
        driver->fault ? "Driver fault reported" : driver->warning ? "Driver warning reported" :
        driver->status_incomplete ? "Driver status incomplete" : "No monitored fault flags reported";
    label_text(s->status, status);
    if (driver->fault) ui_value_set_color(s->status, ui_theme_get_active() == UI_THEME_CLASSIC ? UI_TEXT_ERROR : UI_DANGER_BRIGHT, 0);
    else if (driver->warning || driver->status_incomplete) ui_value_set_color(s->status, UI_WARN, 0);
    else if (driver->status_valid) ui_value_set_color(s->status, UI_OK_BRIGHT, 0);
    else ui_value_set_color(s->status, UI_TEXT_DIM, 0);
    snprintf(s->text, sizeof(s->text),
        "Run current: %s\nHold current: %s\nDriver temperature: %s\n\n%s%s\n\n"
        "These are Klipper's last reported driver readings. Disabled drivers may have no status sample. "
        "Open-load flags can occur at low current or with motors disabled.%s",
        run, hold, temperature,
        driver->status_valid ? (driver->flags[0] ? driver->flags :
            driver->status_incomplete ? "Some monitored flags could not be read." :
                                        "No monitored warning/fault flags in the sample.") :
            "Status unavailable: driver disabled, not yet sampled, or unsupported.",
        driver->status_incomplete && driver->flags[0] ? "\nSome monitored flags could not be read." : "",
        s->snapshot.drivers_truncated ? " Some drivers were omitted." : "");
    label_text(s->body, s->text);
}

static void refresh(lv_timer_t *timer)
{
    if (!s || !s->popup || (timer && timer != s->timer)) return;
    if (!owns_printer()) {
        uint32_t expected_epoch = s_epoch + 1;
        close_editor();
        if (s_epoch != expected_epoch || !s->popup || owns_printer()) return;
        if (s->timer) { lv_timer_delete(s->timer); s->timer = NULL; }
        if (s->view == VIEW_DISTANCE) {
            label_text(s->result, "Printer changed. Close and reopen the calculator.");
            label_text(s->reference, "");
        } else {
            if (s->view == VIEW_LIMITS) render_limits(false, "Printer changed. Close and reopen.");
            else render_drivers(false, "Printer changed. Close and reopen.");
        }
        return;
    }
    if (!s->timer) {
        const char *message = "Live refresh unavailable. Close and reopen.";
        if (s->view == VIEW_LIMITS) render_limits(false, message);
        else if (s->view == VIEW_DRIVERS) render_drivers(false, message);
        else label_text(s->reference, "Live reference unavailable. Local calculations still work.");
        return;
    }
    uint32_t epoch = s_epoch, owner = s->owner;
    motion_diagnostics_controller_snapshot(&s->snapshot);
    if (epoch != s_epoch || !s->popup || owner != moonraker_config_generation()) return;
    moonraker_state_t state;
    moonraker_state_snapshot(&state);
    if (epoch != s_epoch || !s->popup || owner != moonraker_config_generation()) return;
    const char *reason = printer_connection_reason(&state);
    bool live = !reason[0] && s->snapshot.owner_generation == s->owner;
    const char *unavailable = reason[0] ? reason : "Waiting for current printer readings.";
    if (s->view == VIEW_LIMITS) render_limits(live, live ? NULL : unavailable);
    else if (s->view == VIEW_DRIVERS) render_drivers(live, live ? NULL : unavailable);
    else {
        if (!live) {
            label_text(s->reference, "Configured rotation distance unavailable. Local calculations still work; no printer settings are changed.");
            return;
        }
        char x[40], y[40], z[40];
        format_value(x, sizeof(x), s->snapshot.rotation_valid[0], s->snapshot.rotation_distance[0], "mm");
        format_value(y, sizeof(y), s->snapshot.rotation_valid[1], s->snapshot.rotation_distance[1], "mm");
        format_value(z, sizeof(z), s->snapshot.rotation_valid[2], s->snapshot.rotation_distance[2], "mm");
        snprintf(s->text, sizeof(s->text), "Configured rotation distance: X %s / Y %s / Z %s", x, y, z);
        label_text(s->reference, !s->snapshot.rotation_valid[0] &&
            !s->snapshot.rotation_valid[1] && !s->snapshot.rotation_valid[2]
            ? "Configured rotation distance: not reported by this printer." : s->text);
    }
}

static void show_view(motion_view_t view)
{
    if (!init()) return;
    if (s->popup && s->view == view && owns_printer()) {
        lv_obj_move_foreground(s->popup);
        if (s->editor) lv_obj_move_foreground(s->editor);
        return;
    }
    uint32_t owner = moonraker_config_generation(), expected_epoch = s_epoch + 1;
    close_popup();
    if (s_epoch != expected_epoch || s->popup || owner != moonraker_config_generation()) return;
    s->owner = owner;
    s->view = view;
    s->popup = ui_popup_create(lv_layer_top(), popup_width(view == VIEW_LIMITS ? 720 : 780),
        popup_height(view == VIEW_LIMITS ? 440 : 500), UI_POPUP_STANDARD);
    if (!s->popup) return;
    lv_obj_add_event_cb(s->popup, popup_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = layout_body(s->popup, view == VIEW_LIMITS ? "Motion limits" :
        view == VIEW_DRIVERS ? "TMC driver diagnostics" : "Axis distance calculator");
    if (view == VIEW_LIMITS) {
        s->status = layout_label(body, "Waiting for live limits", true);
        const char *labels[] = {"Maximum velocity", "Maximum acceleration", "Square-corner velocity", "Minimum cruise ratio"};
        for (size_t i = 0; i < 4; ++i) {
            lv_obj_t *pair = layout_pair(body);
            lv_obj_t *name = layout_label(pair, labels[i], false);
            s->limits[i] = layout_label(pair, "Not reported", false);
            layout_cell(name, 0); layout_cell(s->limits[i], 1);
            lv_obj_set_style_text_align(s->limits[i],LV_TEXT_ALIGN_RIGHT,0);
            ui_apply_divider_border(pair,LV_BORDER_SIDE_BOTTOM);
            lv_obj_set_style_pad_bottom(pair,10,0);
            lv_obj_add_event_cb(s->limits[i], limit_fit, LV_EVENT_SIZE_CHANGED, NULL);
        }
        layout_label(body, "Runtime values may differ from printer.cfg during a print.", true);
    } else if (view == VIEW_DRIVERS) {
        s->driver_selector = lv_dropdown_create(body);
        lv_obj_set_size(s->driver_selector, LV_PCT(100), 54);
        ui_selector_style(s->driver_selector, UI_FONT_BODY);
        lv_dropdown_set_options(s->driver_selector, "Waiting for drivers...");
        lv_obj_add_event_cb(s->driver_selector, driver_selected_cb, LV_EVENT_VALUE_CHANGED, NULL);
        s->status = layout_label(body, "Waiting for driver status", true);
        s->body = layout_label(body, "Waiting for data...", false);
    } else {
        layout_label(body, "Calculate rotation distance from the axis hardware. Retain gear_ratio for geared axes.", true);
        s->mode = lv_dropdown_create(body);
        lv_obj_set_size(s->mode, LV_PCT(100), 54);
        ui_selector_style(s->mode, UI_FONT_BODY);
        lv_dropdown_set_options(s->mode, "Belt and pulley\nLeadscrew");
        lv_obj_add_event_cb(s->mode, mode_cb, LV_EVENT_VALUE_CHANGED, NULL);
        lv_obj_t *pair = layout_pair(body);
        static const int32_t input_rows[] = {LV_GRID_CONTENT, LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
        lv_obj_set_grid_dsc_array(pair, layout_columns, input_rows);
        lv_obj_set_style_pad_row(pair, UI_GAP_ROW, 0);
        for (unsigned i = 0; i < 2; ++i) {
            lv_obj_t *label = layout_label(pair, i == 0 ? "Belt pitch (mm)" : "Pulley teeth", true);
            lv_obj_set_grid_cell(label, LV_GRID_ALIGN_STRETCH, i, 1, LV_GRID_ALIGN_END, 0, 1);
            lv_obj_t *field = ui_popup_add_textarea(pair, 354, 56, LV_ALIGN_TOP_LEFT,
                0, 0, true, false, 18, i == 0 ? "Pitch" : "Teeth or thread starts",
                i == 0 ? "2" : "20", i == 0 ? "0123456789." : "0123456789");
            /* one-line textareas reset their height to content; provide a
             * touch-sized minimum after construction and center the number. */
            lv_obj_set_style_text_font(field, UI_FONT_BODY_LARGE, 0);
            lv_obj_set_style_min_height(field, 56, 0);
            lv_obj_set_style_pad_ver(field, (56 - UI_FONT_BODY_LARGE->line_height - 2) / 2, 0);
            lv_obj_set_grid_cell(field, LV_GRID_ALIGN_STRETCH, i, 1, LV_GRID_ALIGN_START, 1, 1);
            lv_obj_add_event_cb(field, field_cb, LV_EVENT_CLICKED, NULL);
            if (i == 0) { s->pitch_label = label; s->pitch = field; }
            else { s->count_label = label; s->count = field; }
        }
        s->result = layout_label(body, "Enter the hardware measurements, then Calculate.", false);
        s->reference = layout_label(body, "Config reference: waiting for printer data.", true);
        layout_label(body, "For leadscrews, use thread pitch and the number of starts. No motion or configuration changes are sent.", true);
    }
    lv_obj_t *footer = layout_footer(s->popup);
    s->close = ui_popup_add_action_at(footer, UI_POPUP_ACTION_CLOSE, "Close",
        0, 0, 170, 48, close_cb, NULL, NULL);
    if (view == VIEW_DISTANCE) {
        s->calculate = ui_popup_add_action_at(footer, UI_POPUP_ACTION_PRIMARY, "Calculate",
            0, 0, 180, 48, calculate_cb, NULL, NULL);
        lv_obj_set_flex_grow(s->close, 1); lv_obj_set_flex_grow(s->calculate, 1);
    }
    watch_fields();
    s->timer = lv_timer_create(refresh, 500, NULL);
    refresh(NULL);
}

static void limits_cb(lv_event_t *event) { if (action_owned(event,0)) show_view(VIEW_LIMITS); }
static void distance_cb(lv_event_t *event) { if (action_owned(event,1)) show_view(VIEW_DISTANCE); }
static void drivers_cb(lv_event_t *event) { if (action_owned(event,2)) show_view(VIEW_DRIVERS); }

void ui_motion_diagnostics_create(lv_obj_t *card)
{
    if (!card || !init()) return;
    close_popup();
    s_card = card; s_card_owner = moonraker_config_generation();
    memset(s_actions, 0, sizeof(s_actions));
    lv_obj_add_event_cb(card, card_deleted, LV_EVENT_DELETE, NULL);
    const char *labels[] = {"Limits", "Distance", "Drivers"};
    lv_event_cb_t callbacks[] = {limits_cb, distance_cb, drivers_cb};
    for (size_t i = 0; i < 3; ++i) {
        lv_obj_t *button = ui_button_create(card, UI_BUTTON_OUTLINED, labels[i]);
        if (!button) continue;
        s_actions[i] = button;
        ui_calibration_layout_motion_action(button,(unsigned)i,true);
        lv_obj_set_style_pad_hor(button, 1, 0);
        ui_text_fit_single_line(lv_obj_get_child(button,0),UI_FONT_BODY_LARGE);
        lv_label_set_long_mode(lv_obj_get_child(button, 0), LV_LABEL_LONG_CLIP);
        lv_obj_add_event_cb(button, callbacks[i], LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(button, action_deleted, LV_EVENT_DELETE, NULL);
    }
}

void ui_motion_diagnostics_hide(void) { close_popup(); }
