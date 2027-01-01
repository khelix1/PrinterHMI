#include "ui_printer_live_status.h"
#include "ui_text.h"

#include "printer_controller.h"
#include "ui_theme.h"
#include "ui_studio_layout.h"
#include "ui_popup.h"
#include "moonraker_config_controller.h"
#include "printer_connection_policy.h"
#include "ui_toast.h"
#include "ui_value_update.h"
#include <string.h>
#include <math.h>

#include <stdint.h>
#include <stdio.h>

typedef enum {
    PRINTER_TUNING_SPEED = 0,
    PRINTER_TUNING_FLOW
} printer_tuning_kind_t;

static ui_printer_live_status_send_gcode_cb_t
    s_send_gcode_cb = NULL;

static lv_obj_t *s_speed_factor_slider = NULL;
static lv_obj_t *s_flow_factor_slider = NULL;
static lv_obj_t *s_speed_factor_value = NULL;
static lv_obj_t *s_flow_factor_value = NULL;

/* Tuning widget references belong to one Printer page, across all themes. */
static lv_obj_t *s_tuning_owner;
static lv_obj_t *s_studio_position, *s_studio_motion_owner, *s_studio_tuning_popup, *s_studio_tune_button;
static uint32_t s_tuning_generation, s_tuning_epoch;
static bool s_tuning_dispatching;
static uint32_t s_factor_owner[2], s_factor_sent_at[2], s_factor_job[2];
static struct { bool active; uint32_t epoch, job; } s_factor_gesture[2];
static bool s_factor_accepted[2];
static void studio_tuning_close(lv_event_t *event);
static void tuning_field_deleted(lv_event_t *event)
{
    lv_obj_t *target = lv_event_get_target(event);
    if (target == s_speed_factor_slider) s_speed_factor_slider = NULL;
    else if (target == s_flow_factor_slider) s_flow_factor_slider = NULL;
    else if (target == s_speed_factor_value) s_speed_factor_value = NULL;
    else if (target == s_flow_factor_value) s_flow_factor_value = NULL;
    else return;
    ++s_tuning_epoch;
}
static void watch_tuning_fields(void)
{
    lv_obj_t *fields[] = {s_speed_factor_slider, s_flow_factor_slider, s_speed_factor_value, s_flow_factor_value};
    for (size_t i = 0; i < 4; ++i)
        if (fields[i]) lv_obj_add_event_cb(fields[i], tuning_field_deleted, LV_EVENT_DELETE, NULL);
}
static void tuning_owner_deleted(lv_event_t *event)
{
    if (lv_event_get_target(event) != s_tuning_owner) return;
    s_speed_factor_slider = s_flow_factor_slider = NULL;
    s_speed_factor_value = s_flow_factor_value = NULL;
    s_tuning_owner = NULL;
    s_send_gcode_cb = NULL;
    ++s_tuning_epoch;
    studio_tuning_close(NULL);
}

static int s_pending_speed_factor = -1;
static int s_pending_flow_factor = -1;


static int clamp_factor(int value)
{
    if (value < 50) {
        return 50;
    }

    if (value > 150) {
        return 150;
    }

    return value;
}


static void set_factor_value_text(
    lv_obj_t *label,
    int value)
{
    if (!label) {
        return;
    }

    char text[16];

    lv_snprintf(
        text,
        sizeof(text),
        "%d%%",
        value);

    ui_value_set_text(label, text);
}


static void tuning_slider_event_cb(lv_event_t *event)
{
    if (!event || s_tuning_dispatching || !s_tuning_owner ||
        s_tuning_generation != moonraker_config_generation()) return;
    lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_VALUE_CHANGED && code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESSED && code != LV_EVENT_PRESS_LOST) return;
    printer_tuning_kind_t kind = (printer_tuning_kind_t)(intptr_t)lv_event_get_user_data(event);
    if (kind != PRINTER_TUNING_SPEED && kind != PRINTER_TUNING_FLOW) return;
    lv_obj_t *slider = kind == PRINTER_TUNING_SPEED ? s_speed_factor_slider : s_flow_factor_slider;
    if (!slider || lv_event_get_target(event) != slider) return;
    bool started = s_factor_gesture[kind].active;
    if (code != LV_EVENT_VALUE_CHANGED) s_factor_gesture[kind].active = false;
    if (code == LV_EVENT_PRESS_LOST || lv_obj_has_state(slider, LV_STATE_DISABLED)) return;
    moonraker_state_t live;
    moonraker_state_snapshot(&live);
    if (printer_connection_reason(&live)[0]) return;
    if (code == LV_EVENT_PRESSED) {
        s_factor_gesture[kind].active = true;
        s_factor_gesture[kind].epoch = s_tuning_epoch;
        s_factor_gesture[kind].job = live.print_job_revision;
        return;
    }
    if (!started || s_factor_gesture[kind].epoch != s_tuning_epoch ||
        s_factor_gesture[kind].job != live.print_job_revision) return;
    int value = clamp_factor(lv_slider_get_value(slider));
    set_factor_value_text(kind == PRINTER_TUNING_SPEED ? s_speed_factor_value : s_flow_factor_value, value);
    if (code != LV_EVENT_RELEASED) return;
    int *pending = kind == PRINTER_TUNING_SPEED ? &s_pending_speed_factor : &s_pending_flow_factor;
    if (*pending == value && s_factor_owner[kind] == s_tuning_generation &&
        s_factor_job[kind] == live.print_job_revision &&
        s_factor_accepted[kind] && lv_tick_elaps(s_factor_sent_at[kind]) < 5000) return;
    uint32_t owner = s_tuning_generation, epoch = s_tuning_epoch;
    ui_printer_live_status_send_gcode_cb_t send = s_send_gcode_cb;
    char command[24];
    lv_snprintf(command, sizeof(command), kind == PRINTER_TUNING_SPEED ? "M220 S%d" : "M221 S%d", value);
    s_tuning_dispatching = true;
    bool accepted = send && send(command);
    s_tuning_dispatching = false;
    if (owner != moonraker_config_generation()) return;
    /* Keep the selected input on rejection; accepted state awaits telemetry. */
    *pending = value;
    s_factor_owner[kind] = owner;
    s_factor_job[kind] = live.print_job_revision;
    s_factor_accepted[kind] = accepted;
    s_factor_sent_at[kind] = lv_tick_get();
    if (!s_tuning_owner || epoch != s_tuning_epoch) return;
    if (!accepted) ui_toast_show(UI_STATUS_DANGER, "PRINT TUNING", "Send failed. Selected value kept; check connection and retry.");
}


static lv_obj_t *create_tuning_slider(
    lv_obj_t *parent,
    int x,
    int y,
    lv_color_t accent,
    printer_tuning_kind_t kind)
{
    lv_obj_t *slider =
        lv_slider_create(parent);

    if (!slider) {
        return NULL;
    }

    lv_obj_set_size(
        slider,
        200,
        12);

    lv_obj_set_pos(
        slider,
        x,
        y);

    lv_slider_set_range(
        slider,
        50,
        150);

    lv_slider_set_value(
        slider,
        100,
        LV_ANIM_OFF);

    lv_obj_set_style_radius(
        slider,
        LV_RADIUS_CIRCLE,
        LV_PART_MAIN);

    lv_obj_set_style_bg_color(
        slider,
        UI_BG_DEEP,
        LV_PART_MAIN);

    lv_obj_set_style_bg_opa(
        slider,
        LV_OPA_COVER,
        LV_PART_MAIN);

    lv_obj_set_style_border_color(
        slider,
        UI_BORDER_SOFT,
        LV_PART_MAIN);

    lv_obj_set_style_border_width(
        slider,
        UI_BORDER_THIN,
        LV_PART_MAIN);

    lv_obj_set_style_radius(
        slider,
        LV_RADIUS_CIRCLE,
        LV_PART_INDICATOR);

    lv_obj_set_style_bg_color(
        slider,
        accent,
        LV_PART_INDICATOR);

    lv_obj_set_style_bg_opa(
        slider,
        LV_OPA_COVER,
        LV_PART_INDICATOR);

    lv_obj_set_style_radius(
        slider,
        LV_RADIUS_CIRCLE,
        LV_PART_KNOB);

    lv_obj_set_style_bg_color(
        slider,
        UI_TEXT_BRIGHT,
        LV_PART_KNOB);

    lv_obj_set_style_bg_opa(
        slider,
        LV_OPA_COVER,
        LV_PART_KNOB);

    lv_obj_set_style_border_color(
        slider,
        accent,
        LV_PART_KNOB);

    lv_obj_set_style_border_width(
        slider,
        UI_BORDER_STRONG,
        LV_PART_KNOB);

    lv_obj_set_style_pad_all(
        slider,
        ui_theme_density_metric(4, 6, 8),
        LV_PART_KNOB);

    lv_obj_add_event_cb(
        slider,
        tuning_slider_event_cb,
        LV_EVENT_VALUE_CHANGED,
        (void *)(intptr_t)kind);

    lv_obj_add_event_cb(
        slider,
        tuning_slider_event_cb,
        LV_EVENT_RELEASED,
        (void *)(intptr_t)kind);

    lv_obj_add_event_cb(slider, tuning_slider_event_cb, LV_EVENT_PRESSED, (void *)(intptr_t)kind);
    lv_obj_add_event_cb(slider, tuning_slider_event_cb, LV_EVENT_PRESS_LOST, (void *)(intptr_t)kind);

    return slider;
}


static void refresh_filament_label(
    lv_obj_t *label,
    bool moonraker_online,
    const moonraker_filament_state_t *state)
{
    if (!label) return;

    size_t present = 0;
    size_t enabled = 0;

    moonraker_filament_status_t status =
        moonraker_filament_state_status(
            state,
            &present,
            &enabled);

    char text[40];

    if (state &&
        state->discovered &&
        state->total_count > 0 &&
        !moonraker_online) {
        snprintf(text, sizeof(text), "FILAMENT\nOFFLINE");
        ui_apply_label_error(label);
    } else {
        switch (status) {
            case MOONRAKER_FILAMENT_ABSENT:
                snprintf(text, sizeof(text), "FILAMENT\nN/A");
                ui_apply_label_dim(label);
                break;

            case MOONRAKER_FILAMENT_CHECKING:
                snprintf(text, sizeof(text), "FILAMENT\nCHECKING");
                ui_apply_label_warning(label);
                break;

            case MOONRAKER_FILAMENT_READY:
                if (enabled <= 1) {
                    snprintf(
                        text,
                        sizeof(text),
                        "FILAMENT\nPRESENT");
                } else {
                    snprintf(
                        text,
                        sizeof(text),
                        "FILAMENT\n%u/%u PRESENT",
                        (unsigned)present,
                        (unsigned)enabled);
                }
                ui_apply_label_success(label);
                break;

            case MOONRAKER_FILAMENT_RUNOUT:
                if (enabled <= 1) {
                    snprintf(
                        text,
                        sizeof(text),
                        "FILAMENT\nRUNOUT");
                } else {
                    snprintf(
                        text,
                        sizeof(text),
                        "FILAMENT\n%u/%u RUNOUT",
                        (unsigned)present,
                        (unsigned)enabled);
                }
                ui_apply_label_error(label);
                break;

            case MOONRAKER_FILAMENT_DISABLED:
                snprintf(text, sizeof(text), "FILAMENT\nDISABLED");
                ui_apply_label_dim(label);
                break;

            case MOONRAKER_FILAMENT_UNKNOWN:
            default:
                snprintf(text, sizeof(text), "FILAMENT\n--");
                ui_apply_label_dim(label);
                break;
        }
    }

    /*
     * The Printer-page filament value owns the control entry point.
     * Show an affordance only when a real sensor is available.
     */
    if (state &&
        state->discovered &&
        state->total_count > 0) {
        size_t used = strlen(text);

        if (used < sizeof(text)) {
            snprintf(
                text + used,
                sizeof(text) - used,
                " " LV_SYMBOL_RIGHT);
        }
    }

    if(ui_theme_is_studio()) {char *value=strchr(text,'\n');if(value)memmove(text,value+1,strlen(value+1)+1);}
    ui_value_set_text(label, text);
}


static void refresh_factor_slider(
    lv_obj_t *slider, lv_obj_t *value_label, double reported_factor, int *pending_factor)
{
    if (!slider || !value_label || !pending_factor || !s_tuning_owner) return;
    size_t kind = pending_factor == &s_pending_speed_factor ? PRINTER_TUNING_SPEED : PRINTER_TUNING_FLOW;
    uint32_t owner = moonraker_config_generation();
    moonraker_state_t live;
    moonraker_state_snapshot(&live);
    bool ready = s_tuning_generation == owner && !printer_connection_reason(&live)[0] && s_send_gcode_cb;
    if (ready && !s_tuning_dispatching) lv_obj_remove_state(slider, LV_STATE_DISABLED);
    else lv_obj_add_state(slider, LV_STATE_DISABLED);
    if (!ready) s_factor_gesture[kind].active = false;
    bool reported_valid = isfinite(reported_factor) && reported_factor > 0;
    double bounded = reported_valid ? fmin(150, fmax(50, reported_factor)) : 100;
    int reported = (int)(bounded + 0.5);
    int displayed = reported;
    bool timed_out = false;
    if (*pending_factor >= 0) {
        if (s_factor_owner[kind] != owner || s_factor_job[kind] != live.print_job_revision ||
            (ready && reported_valid && fabs(reported_factor - *pending_factor) < 0.5)) {
            *pending_factor = -1;
            s_factor_accepted[kind] = false;
        } else if (s_factor_accepted[kind] && lv_tick_elaps(s_factor_sent_at[kind]) >= 5000) {
            *pending_factor = -1;
            s_factor_accepted[kind] = false;
            timed_out = ready;
        } else if (s_factor_owner[kind] == s_tuning_generation) displayed = *pending_factor;
    }
    if (!ready) {
        ui_value_set_text(value_label, "--%");
    } else if (!lv_obj_has_state(slider, LV_STATE_PRESSED)) {
        if (lv_slider_get_value(slider) != displayed) lv_slider_set_value(slider, displayed, LV_ANIM_OFF);
        if (reported_valid || *pending_factor >= 0) set_factor_value_text(value_label, displayed);
        else ui_value_set_text(value_label, "--%");
    }
    /* Notifications run last: their callbacks may retire the page. */
    if (timed_out) ui_toast_show(UI_STATUS_WARNING, "PRINT TUNING",
        "Update unconfirmed. Check printer before retrying.");
}


static void studio_tuning_deleted(lv_event_t *e)
{
    if (lv_event_get_target(e) != s_studio_tuning_popup) return;
    ++s_tuning_epoch;
    s_studio_tuning_popup=NULL;
    s_speed_factor_slider=s_flow_factor_slider=s_speed_factor_value=s_flow_factor_value=NULL;
}
static void studio_tuning_close(lv_event_t *e)
{
    (void)e;if(s_studio_tuning_popup)lv_obj_delete(s_studio_tuning_popup);
}
static void studio_tuning_open(lv_event_t *e)
{
    if (e && (lv_event_get_code(e) != LV_EVENT_CLICKED || lv_event_get_target(e) != s_studio_tune_button)) return;
    if (!s_tuning_owner || s_tuning_dispatching || s_tuning_generation != moonraker_config_generation()) return;
    moonraker_state_t live;moonraker_state_snapshot(&live);
    if (printer_connection_reason(&live)[0]) return;
    if(s_studio_tuning_popup){lv_obj_move_foreground(s_studio_tuning_popup);return;}
    ++s_tuning_epoch;
    s_studio_tuning_popup=ui_popup_create(lv_layer_top(),680,280,UI_POPUP_STANDARD);
    if(!s_studio_tuning_popup)return;
    lv_obj_add_event_cb(s_studio_tuning_popup,studio_tuning_deleted,LV_EVENT_DELETE,NULL);
    studio_text(s_studio_tuning_popup,"Print tuning",24,20,500,UI_FONT_TITLE,UI_TEXT);
    studio_text(s_studio_tuning_popup,"Speed",24,80,280,UI_FONT_BODY,UI_TEXT_DIM);
    studio_text(s_studio_tuning_popup,"Flow",356,80,280,UI_FONT_BODY,UI_TEXT_DIM);
    s_speed_factor_value=studio_text(s_studio_tuning_popup,"--%",24,110,280,UI_FONT_VALUE_SMALL,UI_TEXT);
    s_flow_factor_value=studio_text(s_studio_tuning_popup,"--%",356,110,280,UI_FONT_VALUE_SMALL,UI_TEXT);
    s_speed_factor_slider=create_tuning_slider(s_studio_tuning_popup,24,164,UI_ACCENT,PRINTER_TUNING_SPEED);
    s_flow_factor_slider=create_tuning_slider(s_studio_tuning_popup,356,164,UI_OK_BRIGHT,PRINTER_TUNING_FLOW);
    watch_tuning_fields();
    moonraker_state_t state;moonraker_state_snapshot(&state);
    studio_action(s_studio_tuning_popup,"Close",496,214,160,48,studio_tuning_close,NULL);
    uint32_t epoch = s_tuning_epoch;
    refresh_factor_slider(s_speed_factor_slider,s_speed_factor_value,state.speed_factor,&s_pending_speed_factor);
    if (epoch != s_tuning_epoch) return;
    refresh_factor_slider(s_flow_factor_slider,s_flow_factor_value,state.flow_factor,&s_pending_flow_factor);
}
static void studio_motion_deleted(lv_event_t *e)
{
    if (lv_event_get_target(e) != s_studio_motion_owner) return;
    s_studio_motion_owner=s_studio_tune_button=NULL;
    ++s_tuning_epoch;
    studio_tuning_close(NULL);s_studio_position=NULL;
    s_speed_factor_slider=s_flow_factor_slider=s_speed_factor_value=s_flow_factor_value=NULL;
}
static void studio_motion_refresh(void)
{
    if(!s_studio_position)return;
    moonraker_state_t state;moonraker_state_snapshot(&state);
    bool current = s_tuning_generation == moonraker_config_generation();
    if (s_studio_tune_button) {
        if (current && !printer_connection_reason(&state)[0])
            lv_obj_remove_state(s_studio_tune_button, LV_STATE_DISABLED);
        else
            lv_obj_add_state(s_studio_tune_button, LV_STATE_DISABLED);
    }
    char text[128];
    if(current && state.moonraker_ok && state.live_data_ok && state.toolhead_position_valid &&
       isfinite(state.toolhead_x) && isfinite(state.toolhead_y) && isfinite(state.toolhead_z))snprintf(text,sizeof(text),"X %.1f    Y %.1f    Z %.2f",state.toolhead_x,state.toolhead_y,state.toolhead_z);
    else snprintf(text,sizeof(text),"X --    Y --    Z --");
    ui_value_set_text(s_studio_position,text);

}
static void studio_motion_create(lv_obj_t *card,lv_obj_t **speed,lv_obj_t **flow,lv_obj_t **layer,lv_obj_t **filament,lv_event_cb_t filament_cb)
{
    s_studio_motion_owner=card;
    /* The image well occupies y=0..239; telemetry stays below it. */
    s_studio_position=studio_text(card,"X --    Y --    Z --",0,252,508,UI_FONT_BODY,UI_TEXT);
    s_studio_tune_button=studio_action(card,"Tune",524,246,96,44,studio_tuning_open,NULL);
    studio_rule(card,0,302,620,1);
    studio_text(card,"Speed",0,310,130,UI_FONT_CAPTION,UI_TEXT_DIM);
    studio_text(card,"Flow",144,310,130,UI_FONT_CAPTION,UI_TEXT_DIM);
    studio_text(card,"Layer",288,310,172,UI_FONT_CAPTION,UI_TEXT_DIM);
    studio_text(card,"Filament",474,310,146,UI_FONT_CAPTION,UI_TEXT_DIM);
    *speed=studio_text(card,"-- mm/s",0,332,130,UI_FONT_CAPTION,UI_TEXT);
    *flow=studio_text(card,"-- mm3/s",144,332,130,UI_FONT_CAPTION,UI_TEXT);
    *layer=studio_text(card,"-- / --",288,332,172,UI_FONT_CAPTION,UI_TEXT);
    *filament=studio_text(card,"--",474,332,146,UI_FONT_CAPTION,UI_TEXT);
    if(filament_cb){lv_obj_add_flag(*filament,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(*filament,filament_cb,LV_EVENT_CLICKED,NULL);}
    lv_obj_add_event_cb(card,studio_motion_deleted,LV_EVENT_DELETE,NULL);
    studio_motion_refresh();
}

void ui_printer_live_status_create(
    lv_obj_t *parent,
    lv_obj_t **speed_label,
    lv_obj_t **flow_label,
    lv_obj_t **layer_label,
    lv_obj_t **filament_label,
    lv_event_cb_t filament_event_cb,
    double initial_speed_factor,
    double initial_flow_factor,
    ui_printer_live_status_send_gcode_cb_t send_gcode_cb)
{
    if (!parent) {
        return;
    }

    /*
     * Requests survive recreation only for their captured printer. Rejected
     * drafts remain retryable; accepted values have a bounded telemetry wait.
     */
    studio_tuning_close(NULL);
    s_studio_motion_owner = s_studio_position = s_studio_tune_button = NULL;
    ++s_tuning_epoch;
    s_tuning_generation = moonraker_config_generation();
    if (s_factor_owner[PRINTER_TUNING_SPEED] != s_tuning_generation) s_pending_speed_factor = -1;
    if (s_factor_owner[PRINTER_TUNING_FLOW] != s_tuning_generation) s_pending_flow_factor = -1;
    s_send_gcode_cb = send_gcode_cb;
    s_speed_factor_slider = s_flow_factor_slider = NULL;
    s_speed_factor_value = s_flow_factor_value = NULL;
    s_tuning_owner = parent;
    lv_obj_add_event_cb(parent, tuning_owner_deleted, LV_EVENT_DELETE, NULL);
    if(ui_theme_is_studio()) {
        studio_motion_create(parent,speed_label,flow_label,layer_label,filament_label,filament_event_cb);
        return;
    }


    /*
     * parent is the 800x220 Active Print panel created by
     * ui_printer_layout.
     */
    lv_obj_t *card = parent;

    lv_obj_set_style_pad_all(card, 0, 0);

    const bool compact_operator_shell = ui_theme_is_operator_shell();
    const int detail_x = compact_operator_shell ? 210 : 330;
    const int detail_col_2_x = compact_operator_shell ? 340 : 445;

    lv_obj_t *title =
        lv_label_create(card);

    lv_label_set_text(
        title,
        ui_text("Active print"));

    ui_apply_text_body_large(title);
    ui_apply_label_dim(title);

    lv_obj_set_pos(title, detail_x, 12);

    ui_create_divider(card,compact_operator_shell?196:310,48,1,156);

    if (layer_label) {
        *layer_label =
            lv_label_create(card);

        lv_label_set_text(
            *layer_label,
            LV_SYMBOL_LIST " LAYER\n-- / --");

        lv_obj_set_width(
            *layer_label,
            105);

        ui_apply_text_body(
            *layer_label);

        ui_apply_label_primary(
            *layer_label);

        lv_obj_set_pos(
            *layer_label,
            detail_x,
            62);
    }

    if (speed_label) {
        *speed_label =
            lv_label_create(card);

        lv_label_set_text(
            *speed_label,
            "SPEED\n-- mm/s");

        lv_obj_set_width(
            *speed_label,
            130);

        ui_apply_text_body(
            *speed_label);

        ui_apply_label_primary(
            *speed_label);

        lv_obj_set_width(
            *speed_label,
            105);

        lv_obj_set_pos(
            *speed_label,
            detail_col_2_x,
            62);
    }

    if (flow_label) {
        *flow_label =
            lv_label_create(card);

        lv_label_set_text(
            *flow_label,
            "FLOW\n-- mm3/s");

        lv_obj_set_width(
            *flow_label,
            105);

        ui_apply_text_body(
            *flow_label);

        ui_apply_label_primary(
            *flow_label);

        lv_obj_set_pos(
            *flow_label,
            compact_operator_shell ? detail_x : 560,
            compact_operator_shell ? 106 : 62);
    }

    if (filament_label) {
        *filament_label =
            lv_label_create(card);

        lv_label_set_text(
            *filament_label,
            "FILAMENT\n--");

        lv_obj_set_width(
            *filament_label,
            105);

        ui_apply_text_body(
            *filament_label);

        ui_apply_label_dim(
            *filament_label);

        lv_obj_set_pos(
            *filament_label,
            compact_operator_shell ? detail_col_2_x : 675,
            compact_operator_shell ? 106 : 62);

        lv_obj_add_flag(
            *filament_label,
            LV_OBJ_FLAG_CLICKABLE);

        if (filament_event_cb) {
            lv_obj_add_event_cb(
                *filament_label,
                filament_event_cb,
                LV_EVENT_CLICKED,
                NULL);
        }
    }

    lv_obj_t *speed_title =
        lv_label_create(card);

    lv_label_set_text(
        speed_title,
        ui_text("SPEED FACTOR"));

    ui_apply_text_caption(speed_title);
    ui_apply_label_dim(speed_title);

    lv_obj_set_pos(
        speed_title,
        detail_x,
        compact_operator_shell ? 150 : 126);

    s_speed_factor_value =
        lv_label_create(card);

    ui_apply_text_body(
        s_speed_factor_value);

    ui_apply_label_bright(
        s_speed_factor_value);

    lv_obj_set_width(
        s_speed_factor_value,
        60);

    lv_obj_set_style_text_align(
        s_speed_factor_value,
        LV_TEXT_ALIGN_RIGHT,
        0);

    lv_obj_set_pos(
        s_speed_factor_value,
        compact_operator_shell ? 390 : 470,
        compact_operator_shell ? 148 : 124);

    set_factor_value_text(
        s_speed_factor_value,
        100);

    s_speed_factor_slider =
        create_tuning_slider(
            card,
            detail_x,
            compact_operator_shell ? 184 : 174,
            UI_ACCENT_CYAN,
            PRINTER_TUNING_SPEED);

    lv_obj_t *flow_title =
        lv_label_create(card);

    lv_label_set_text(
        flow_title,
        ui_text("FLOW FACTOR"));

    ui_apply_text_caption(flow_title);
    ui_apply_label_dim(flow_title);

    lv_obj_set_pos(
        flow_title,
        compact_operator_shell ? detail_x : 575,
        compact_operator_shell ? 206 : 126);

    s_flow_factor_value =
        lv_label_create(card);

    ui_apply_text_body(
        s_flow_factor_value);

    ui_apply_label_bright(
        s_flow_factor_value);

    lv_obj_set_width(
        s_flow_factor_value,
        60);

    lv_obj_set_style_text_align(
        s_flow_factor_value,
        LV_TEXT_ALIGN_RIGHT,
        0);

    lv_obj_set_pos(
        s_flow_factor_value,
        compact_operator_shell ? 390 : 715,
        compact_operator_shell ? 204 : 124);

    set_factor_value_text(
        s_flow_factor_value,
        100);

    s_flow_factor_slider =
        create_tuning_slider(
            card,
            compact_operator_shell ? detail_x : 575,
            compact_operator_shell ? 240 : 174,
            UI_OK,
            PRINTER_TUNING_FLOW);

    watch_tuning_fields();

    /*
     * Do not flash/reset to 100% when returning to the Printer page.
     * Initialize immediately from the latest Moonraker state or from a
     * command that is still awaiting confirmation.
     */
    uint32_t epoch = s_tuning_epoch;
    refresh_factor_slider(
        s_speed_factor_slider,
        s_speed_factor_value,
        initial_speed_factor,
        &s_pending_speed_factor);
    if (epoch != s_tuning_epoch) return;

    refresh_factor_slider(
        s_flow_factor_slider,
        s_flow_factor_value,
        initial_flow_factor,
        &s_pending_flow_factor);
}


void ui_printer_live_status_refresh(
    lv_obj_t *printer_panel,
    lv_obj_t *speed_label,
    lv_obj_t *flow_label,
    lv_obj_t *layer_label,
    lv_obj_t *filament_label,
    double printer_live_velocity,
    double printer_live_flow,
    double printer_speed_factor,
    double printer_flow_factor,
    int printer_current_layer,
    int printer_total_layer,
    bool moonraker_online,
    const moonraker_filament_state_t *filament_state)
{
    /*
     * Filename presentation belongs to the shared status banner.
     * The Active Print card remains visible and contains thumbnail,
     * layer, live speed, live flow, filament, and tuning controls.
     */
    /* Compare against the live owner tree without dereferencing a retired page. */
    bool owns_page = false;
    for (lv_obj_t *owner = s_tuning_owner; owner; owner = lv_obj_get_parent(owner))
        if (owner == printer_panel) { owns_page = true; break; }
    if (!owns_page) return;
    studio_motion_refresh();

    if (speed_label) {
        char text[48];
        if (moonraker_online && isfinite(printer_live_velocity) && printer_live_velocity >= 0)
            snprintf(text, sizeof(text), ui_theme_is_studio() ? "%.0f mm/s" : "SPEED\n%.0f mm/s",
                printer_live_velocity);
        else
            snprintf(text, sizeof(text), "%s-- mm/s", ui_theme_is_studio() ? "" : "SPEED\n");
        ui_value_set_text(speed_label, text);
    }

    if (flow_label) {
        char text[48];
        if (moonraker_online && isfinite(printer_live_flow) && printer_live_flow >= 0)
            snprintf(text, sizeof(text), ui_theme_is_studio() ? "%.1f mm3/s" : "FLOW\n%.1f mm3/s",
                printer_live_flow);
        else
            snprintf(text, sizeof(text), "%s-- mm3/s", ui_theme_is_studio() ? "" : "FLOW\n");
        ui_value_set_text(flow_label, text);
    }

    if (printer_panel && layer_label) {
        char text[48];

        int total =
            moonraker_online ? printer_total_layer : -1;

        int current =
            moonraker_online ? printer_current_layer : -1;


        if (current >= 0 && total > 0) {
            snprintf(
                text,
                sizeof(text),
                ui_theme_is_studio()?"%d / %d":"LAYER\n%d / %d",
                current,
                total);
        } else if (current > 0) {
            snprintf(text, sizeof(text),
                ui_theme_is_studio()?"%d / --":"LAYER\n%d / --", current);
        } else if (total > 0) {
            snprintf(text, sizeof(text),
                ui_theme_is_studio()?"-- / %d":"LAYER\n-- / %d", total);
        } else {
            snprintf(
                text,
                sizeof(text),
                ui_theme_is_studio()?"-- / --":"LAYER\n-- / --");
        }

        ui_value_set_text(
            layer_label,
            text);
    }

    if (printer_panel) {
        refresh_filament_label(
            filament_label,
            moonraker_online,
            filament_state);

        uint32_t epoch = s_tuning_epoch;
        refresh_factor_slider(
            s_speed_factor_slider,
            s_speed_factor_value,
            printer_speed_factor,
            &s_pending_speed_factor);
        if (epoch != s_tuning_epoch) return;

        refresh_factor_slider(
            s_flow_factor_slider,
            s_flow_factor_value,
            printer_flow_factor,
            &s_pending_flow_factor);
    }
}
