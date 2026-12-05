#include "ui_endstop_status.h"
#include <stdio.h>
#include <string.h>
#include "endstop_status_controller.h"
#include "esp_timer.h"
#include "moonraker.h"
#include "moonraker_config_controller.h"
#include "moonraker_live_websocket.h"
#include "ui_popup.h"
#include "ui_calibration_dialog.h"
#include "ui_value_update.h"
#include "printer_connection_policy.h"

static lv_obj_t *s_popup, *s_body, *s_close;
static lv_timer_t *s_timer;
static uint32_t s_owner, s_epoch;
static bool s_query_dispatching;
static int64_t s_next_query;

static void endstop_retire_popup(void)
{
    if (s_timer) lv_timer_delete(s_timer);
    s_timer = NULL;
    s_popup = s_body = s_close = NULL;
    ++s_epoch;
    endstop_status_controller_reset();
}
static void endstop_popup_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) == s_popup) endstop_retire_popup();
}
void ui_endstop_status_close(void)
{
    lv_obj_t *popup = s_popup;
    endstop_retire_popup();
    if (popup) lv_obj_delete(popup);
}
static void body_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) != s_body) return;
    s_body = NULL;
    ++s_epoch;
    if (s_timer) lv_timer_delete(s_timer);
    s_timer = NULL;
    endstop_status_controller_reset();
}
static void close_cb(lv_event_t *event)
{
    if (s_popup && s_close && lv_event_get_code(event) == LV_EVENT_CLICKED &&
        lv_event_get_target_obj(event) == s_close && lv_event_get_current_target_obj(event) == s_close &&
        !lv_obj_has_state(s_close, LV_STATE_DISABLED))
        ui_endstop_status_close();
}

static void close_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) == s_close) s_close = NULL;
}

static void refresh(lv_timer_t *timer)
{
    if (s_query_dispatching || (timer && timer != s_timer) || !s_popup || !s_body) return;
    if (!s_timer) {
        ui_value_set_text(s_body, "Live refresh unavailable. Close and reopen Endstops.");
        return;
    }
    uint32_t epoch = s_epoch, owner = s_owner;
    if (s_owner != moonraker_config_generation()) {
        endstop_status_controller_reset();
        ui_value_set_text(s_body, "Printer changed. Close and reopen Endstops.");
        return;
    }
    moonraker_state_t state;
    moonraker_state_snapshot(&state);
    if (epoch != s_epoch || owner != moonraker_config_generation() || !s_body) return;
    const char *reason = printer_connection_reason(&state);
    bool connected = !reason[0] && moonraker_live_websocket_connected();
    if (epoch != s_epoch || owner != moonraker_config_generation() || !s_body) return;
    if (!connected) {
        endstop_status_controller_reset();
        s_next_query = 0;
        if (reason[0]) {
            char text[144];
            snprintf(text, sizeof(text), "Live readings unavailable. %s", reason);
            ui_value_set_text(s_body, text);
        } else {
            ui_value_set_text(s_body, "Live readings unavailable. Waiting for the WebSocket...");
        }
        return;
    }
    if (!strcmp(state.printer_state, "printing") || !strcmp(state.printer_state, "paused")) {
        endstop_status_controller_reset();
        s_next_query = 0;
        ui_value_set_text(s_body, "Readings paused during a print.\nResume checks when the printer is idle.");
        return;
    }
    endstop_status_snapshot_t status;
    endstop_status_controller_snapshot(&status);
    if (epoch != s_epoch || owner != moonraker_config_generation() || !s_body) return;
    int64_t now = esp_timer_get_time();
    if (!status.waiting && now >= s_next_query &&
        (!status.error[0] || now - status.updated_us >= 2000000LL)) {
        s_next_query = now + 2000000LL;
        s_query_dispatching = true;
        uint32_t id = endstop_status_controller_begin(owner);
        if (epoch != s_epoch || owner != moonraker_config_generation() || !s_body) { s_query_dispatching = false; return; }
        bool accepted = moonraker_live_websocket_request_endstops(id);
        s_query_dispatching = false;
        if (epoch != s_epoch || owner != moonraker_config_generation() || !s_body) return;
        if (!accepted) endstop_status_controller_failed(id, owner, "Could not request endstops. Retrying...");
        if (epoch != s_epoch || owner != moonraker_config_generation() || !s_body) return;
        endstop_status_controller_snapshot(&status);
    }
    if (epoch != s_epoch || owner != moonraker_config_generation() || !s_body) return;
    if (!status.valid) {
        ui_value_set_text(s_body, status.error[0] ? status.error : "Waiting for the first live sample...");
    } else {
        char text[1024] = "";
        size_t used = 0;
        if (status.error[0])
            used = (size_t)snprintf(text, sizeof(text), "%s\n\nLast reported readings:\n", status.error);
        else if (status.waiting)
            used = (size_t)snprintf(text, sizeof(text), "Refreshing. Last reported readings:\n");
        for (size_t i = 0; i < status.count; ++i) {
            int length = snprintf(text + used, sizeof(text) - used, "%s:  %s\n",
                status.items[i].name, status.items[i].triggered ? "TRIGGERED" : "OPEN");
            if (length < 0 || (size_t)length >= sizeof(text) - used) break;
            used += (size_t)length;
        }
        snprintf(text + used, sizeof(text) - used, "%s",
            status.truncated ? "Additional endstops omitted." : status.count ? "" : "No endstops reported.");
        ui_value_set_text(s_body, text);
    }
}

void ui_endstop_status_show(void)
{
    if (s_popup && (s_owner != moonraker_config_generation() || !s_body || !s_close)) ui_endstop_status_close();
    if (s_popup) {
        lv_obj_move_foreground(s_popup);
        if (!s_timer) {
            s_timer = lv_timer_create(refresh, 250, NULL);
            refresh(NULL);
        }
        return;
    }
    ++s_epoch;
    s_owner = moonraker_config_generation();
    s_next_query = 0;
    endstop_status_controller_reset();
    s_popup = ui_cal_dialog_create(lv_layer_top(), 660, 460, UI_POPUP_STANDARD);
    if (!s_popup) return;
    lv_obj_add_event_cb(s_popup, endstop_popup_deleted, LV_EVENT_DELETE, NULL);
    ui_cal_dialog_title_divided(s_popup, "Live endstops");

    lv_obj_t *list = ui_cal_dialog_body(s_popup);
    s_body = ui_cal_dialog_text(list, "Waiting for the first live sample...");
    if (!s_body) { ui_endstop_status_close(); return; }
    ui_apply_custom_label_style(s_body,UI_FONT_BODY,UI_TEXT);
    lv_obj_set_style_text_line_space(s_body,6,0);
    lv_obj_add_event_cb(s_body, body_deleted, LV_EVENT_DELETE, NULL);
    ui_cal_dialog_caption(list,"Live readings every 2 seconds while idle. Sensorless endstops may only trigger during homing.");

    s_close = ui_cal_dialog_action(s_popup, UI_POPUP_ACTION_CLOSE, "Close", close_cb, NULL, NULL);
    if (!s_close) { ui_endstop_status_close(); return; }
    lv_obj_add_event_cb(s_close, close_deleted, LV_EVENT_DELETE, NULL);
    s_timer = lv_timer_create(refresh, 250, NULL);
    refresh(NULL);
}
