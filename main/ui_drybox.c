#include "ui_drybox.h"

#include <string.h>
#include <stdio.h>

#include "esp_log.h"

#include "moonraker.h"
#include "ui_drybox_page.h"
#include "ui_shell.h"
#include "moonraker_config_controller.h"
#include "printer_connection_policy.h"
#include "ui_toast.h"

static const char TAG[] = "ui_drybox";

static ui_drybox_page_t s_page;
static ui_drybox_command_cb_t s_command_cb;
static ui_drybox_status_cb_t s_status_cb;
enum { DRYBOX_STOP_COMMAND = 4, DRYBOX_COMMAND_COUNT };
static const char *const s_commands[DRYBOX_COMMAND_COUNT] = {
    "DRY_PLA", "DRY_PETG", "DRY_HOLD", "DRY_RESUME", "DRY_STOP",
};
static uint32_t s_drybox_owner, s_drybox_epoch, s_sent_owner;
static uint32_t s_sent_at[DRYBOX_COMMAND_COUNT];
static unsigned s_sent_mask;
static bool s_drybox_dispatching;
static ui_drybox_program_t s_active_program =
    UI_DRYBOX_PROGRAM_NONE;


static const char *drybox_banner_text_from_state(
    const moonraker_state_t *state)
{
    if (!state || !state->moonraker_ok) {
        return "DRYBOX OFFLINE";
    }

    if (!strcmp(state->printer_state, "shutdown") || !strcmp(state->printer_state, "error"))
        return "DRYBOX PRINTER FAULT";
    if (printer_connection_reason(state)[0])
        return "DRYBOX WAITING FOR KLIPPER";

    const moonraker_capabilities_t *capabilities =
        &state->capabilities;

    bool available =
        capabilities->has_drybox_center_sensor ||
        capabilities->has_drybox_environment_sensor ||
        capabilities->has_drybox_heater ||
        capabilities->has_drybox_fan ||
        capabilities->has_drybox_macros;

    if (capabilities->discovered && !available) {
        return "DRYBOX UNAVAILABLE";
    }

    if (!capabilities->discovered && !available) return "DRYBOX CHECKING";

    if (state->heater_on) {
        return "DRYBOX HEATING";
    }

    if (state->humidity > 0.0 && state->humidity < 20.0) {
        return "DRYBOX READY";
    }

    return "DRYBOX MONITORING";
}


static const char *drybox_banner_text(void)
{
    moonraker_state_t state;
    moonraker_state_snapshot(&state);
    return drybox_banner_text_from_state(&state);
}


static void refresh_from_state(void)
{
    if (!s_page.panel) {
        return;
    }

    moonraker_state_t state;
    moonraker_state_snapshot(&state);

    bool same = s_drybox_owner == moonraker_config_generation();
    s_active_program = same ? (ui_drybox_program_t)state.drybox_active_program :
                              UI_DRYBOX_PROGRAM_NONE;

    ui_drybox_page_state_t page_state = {
        .banner_text = same ? drybox_banner_text_from_state(&state) : "DRYBOX OFFLINE / PRINTER CHANGED",
        .air_temp = state.air_temp,
        .center_temp = state.chamber_temp,
        .humidity = state.humidity,
        .heater_target = state.heater_target,
        .heater_on = state.heater_on,
        .fan_speed = state.drybox_fan_speed,
        .active_program = s_active_program,
    };

    ui_drybox_page_refresh(&s_page, &page_state);
}


static void drybox_page_action(
    const char *command,
    lv_event_t *event)
{
    if (!command || !s_page.panel || s_drybox_dispatching ||
        s_drybox_owner != moonraker_config_generation()) return;
    if (event && lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (!strcmp(command,"DRY_STATUS")) { if(s_status_cb)s_status_cb(event);return; }
    unsigned action = 0;
    while (action < DRYBOX_COMMAND_COUNT && strcmp(command, s_commands[action])) ++action;
    if (action == DRYBOX_COMMAND_COUNT || !s_command_cb) return;
    uint32_t owner=s_drybox_owner,epoch=s_drybox_epoch;
    lv_obj_t *panel=s_page.panel;
    moonraker_state_t live;moonraker_state_snapshot(&live);
    if (s_page.panel != panel || epoch != s_drybox_epoch || owner != moonraker_config_generation()) return;
    const char *reason=printer_connection_reason(&live);
    if(reason[0]){ui_toast_show(UI_STATUS_DANGER,"DRYBOX",reason);return;}
    if (s_sent_owner == owner && (s_sent_mask & (1U << action)) && lv_tick_elaps(s_sent_at[action]) < 5000) {
        ui_toast_show(UI_STATUS_INFO,"DRYBOX","Command already sent. Check printer before repeating.");
        return;
    }
    ui_drybox_command_cb_t send=s_command_cb;
    s_drybox_dispatching=true;
    bool accepted=send(s_commands[action]);
    s_drybox_dispatching=false;
    if (accepted && owner == moonraker_config_generation()) {
        if (s_sent_owner != owner) s_sent_mask = 0;
        s_sent_owner = owner;
        s_sent_mask |= 1U << action;
        s_sent_at[action] = lv_tick_get();
        /* A new program request must leave Stop available immediately. */
        if (action != DRYBOX_STOP_COMMAND) s_sent_mask &= ~(1U << DRYBOX_STOP_COMMAND);
    }
    if(!s_page.panel || s_page.panel!=panel || epoch!=s_drybox_epoch || owner!=moonraker_config_generation())return;
    refresh_from_state();
    ui_toast_show(accepted?UI_STATUS_INFO:UI_STATUS_DANGER,"DRYBOX",
        accepted?"Command sent. Waiting for printer status.":"Send failed. Previous program kept; check connection and retry.");
}


void ui_drybox_set_callbacks(
    ui_drybox_command_cb_t command_cb,
    ui_drybox_status_cb_t status_cb)
{
    s_command_cb = command_cb;
    s_status_cb = status_cb;
}


void ui_drybox_show(void)
{
    if (!s_command_cb || !s_status_cb) {
        ESP_LOGE(TAG, "Drybox callbacks are not configured");
        return;
    }

    if(s_page.panel && s_drybox_owner!=moonraker_config_generation())ui_drybox_hide();
    if(!s_page.panel){++s_drybox_epoch;s_drybox_owner=moonraker_config_generation();}
    if (!ui_drybox_page_create(
            &s_page,
            drybox_page_action,
            drybox_banner_text)) {
        ESP_LOGE(TAG, "Drybox page creation failed");
        return;
    }

    refresh_from_state();
}


void ui_drybox_hide(void)
{
    ++s_drybox_epoch;
    ui_drybox_page_cleanup(&s_page);
    ui_shell_raise_topbar();
    ui_shell_raise_nav();
}


void ui_drybox_refresh(void)
{
    refresh_from_state();
}
