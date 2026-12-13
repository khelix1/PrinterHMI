#include "ui_devices_live_values.h"
#include "ui_text.h"
#include "ui_temperature_reading.h"
#include "ui_text_fit.h"
#include "ui_value_update.h"

#include <stdbool.h>
#include <math.h>
#include <string.h>

#include "device_catalog_controller.h"
#include "moonraker.h"
#include "ui_theme.h"
#include "moonraker_config_controller.h"
#include "printer_connection_policy.h"

#define DEVICE_LIVE_VALUE_CAPACITY 48

typedef struct {
    lv_obj_t *owner;
    uint32_t owner_generation;
    lv_obj_t *labels[DEVICE_LIVE_VALUE_CAPACITY];
    size_t catalog_indices[DEVICE_LIVE_VALUE_CAPACITY];
    uint32_t catalog_generations[DEVICE_LIVE_VALUE_CAPACITY];
    size_t count;
} ui_devices_live_values_state_t;

static ui_devices_live_values_state_t s_live;

static bool temperature_available(double value)
{
    return isfinite(value) && value >= -273.15;
}

static bool percentage_available(double value)
{
    return isfinite(value) && value >= 0 && value <= 100;
}

static void format_temperature_pair(char *out, size_t size, double actual,
                                    double target, bool active)
{
    char actual_text[24] = "--", target_text[24] = "--";
    if (ui_temperature_current_valid(actual)) lv_snprintf(actual_text, sizeof(actual_text), "%.1f", actual);
    if (ui_temperature_target_valid(target)) lv_snprintf(target_text, sizeof(target_text), "%.1f", target);
    lv_snprintf(out, size, "%s / %s C%s", actual_text, target_text, active ? "  ACTIVE" : "");
}

static bool format_known_live_value(
    const device_descriptor_t *device,
    const moonraker_state_t *state,
    const moonraker_filament_state_t *filament,
    char *output,
    size_t output_size)
{
    if (!device || !state || !output || output_size == 0) {
        return false;
    }

    for (size_t index = 0;
         index < state->hotend_count && index < sizeof(state->hotends) / sizeof(state->hotends[0]);
         ++index) {
        const moonraker_hotend_t *hotend =
            &state->hotends[index];

        if (strcmp(
                device->object_name,
                hotend->object_name) == 0) {
             if (!ui_temperature_current_valid(hotend->temperature) && !ui_temperature_target_valid(hotend->target))
                 return false;
             format_temperature_pair(output, output_size, hotend->temperature, hotend->target, hotend->active);
            return true;
        }
    }

    if (strcmp(device->object_name, "heater_bed") == 0) {
        if (!ui_temperature_current_valid(state->bed_temp) && !ui_temperature_target_valid(state->bed_target))
            return false;
        format_temperature_pair(output, output_size, state->bed_temp, state->bed_target, false);
        return true;
    }

    if (strcmp(device->object_name, "fan") == 0) {
        if (!percentage_available(state->part_fan_speed)) return false;
        lv_snprintf(
            output,
            output_size,
            "%.0f%%",
                state->part_fan_speed);
        return true;
    }

    if (strcmp(
            device->object_name,
             "temperature_sensor drybox_center") == 0) {
        if (!temperature_available(state->chamber_temp)) return false;
        lv_snprintf(
            output,
            output_size,
            "%.1f C",
            state->chamber_temp);
        return true;
    }

    if (strcmp(
            device->object_name,
             "sht3x drybox_env") == 0) {
        const bool temp = temperature_available(state->air_temp);
        const bool humidity = percentage_available(state->humidity);
        if (!temp && !humidity) return false;
        char air[24] = "--", rh[24] = "--";
        if (temp) lv_snprintf(air, sizeof(air), "%.1f", state->air_temp);
        if (humidity) lv_snprintf(rh, sizeof(rh), "%.0f", state->humidity);
        lv_snprintf(output, output_size, "%s C  %s%% RH", air, rh);
        return true;
    }

    if (strcmp(
            device->object_name,
             "heater_generic drybox_heater") == 0) {
        if (!ui_temperature_target_valid(state->heater_target)) return false;
        lv_snprintf(
            output,
            output_size,
            "%s  TARGET %.0f C",
            state->heater_on ? "ON" : "OFF",
            state->heater_target);
        return true;
    }

    if (strcmp(
            device->object_name,
             "fan_generic drybox_fan") == 0) {
        if (!percentage_available(state->drybox_fan_speed)) return false;
        lv_snprintf(
            output,
            output_size,
            "%.0f%%",
                state->drybox_fan_speed);
        return true;
    }

    if (strcmp(device->object_name, "toolhead") == 0 &&
        state->toolhead_position_valid && isfinite(state->toolhead_x) &&
        isfinite(state->toolhead_y) && isfinite(state->toolhead_z)) {
        lv_snprintf(
            output,
            output_size,
            "X%.1f Y%.1f Z%.2f",
            state->toolhead_x,
            state->toolhead_y,
            state->toolhead_z);
        return true;
    }

    if (filament) {
        for (size_t index = 0;
             index < filament->sensor_count && index < sizeof(filament->sensors) / sizeof(filament->sensors[0]);
             ++index) {
            const moonraker_filament_sensor_t *sensor =
                &filament->sensors[index];

            if (strcmp(
                    device->object_name,
                    sensor->object_name) != 0) {
                continue;
            }

            if (!sensor->enabled) {
                lv_snprintf(
                    output,
                    output_size,
                    "Disabled");
            } else if (!sensor->status_known) {
                lv_snprintf(
                    output,
                    output_size,
                    "Checking");
            } else {
                lv_snprintf(
                    output,
                    output_size,
                    "%s",
                    sensor->filament_detected
                        ? "Filament present"
                        : "Runout");
            }

            return true;
        }
    }

    return false;
}




static void live_owner_deleted(lv_event_t *event)
{
    if (lv_event_get_target(event) == s_live.owner) ui_devices_live_values_close();
}

static void live_label_deleted(lv_event_t *event)
{
    lv_obj_t *label = lv_event_get_target(event);
    for (size_t i = 0; i < s_live.count; ++i)
        if (s_live.labels[i] == label) s_live.labels[i] = NULL;
}

void ui_devices_live_values_init(
    lv_obj_t *owner)
{
    ui_devices_live_values_close();
    s_live.owner = owner;
    s_live.owner_generation = moonraker_config_generation();
    if (owner) lv_obj_add_event_cb(owner, live_owner_deleted, LV_EVENT_DELETE, NULL);
}


void ui_devices_live_values_clear(void)
{
    for (size_t index = 0;
         index < DEVICE_LIVE_VALUE_CAPACITY;
         ++index) {
        if (s_live.labels[index])
            lv_obj_remove_event_cb(s_live.labels[index], live_label_deleted);
        s_live.labels[index] = NULL;
        s_live.catalog_indices[index] = 0;
    }

    s_live.count = 0;
}


void ui_devices_live_values_register(
    size_t visible_index,
    lv_obj_t *value_label,
    size_t catalog_index,
    uint32_t catalog_generation)
{
    if (!s_live.owner ||
        !value_label ||
        visible_index >= DEVICE_LIVE_VALUE_CAPACITY) {
        return;
    }

    if (s_live.labels[visible_index])
        lv_obj_remove_event_cb(s_live.labels[visible_index], live_label_deleted);
    s_live.labels[visible_index] = value_label;
    lv_obj_add_event_cb(value_label, live_label_deleted, LV_EVENT_DELETE, NULL);
    s_live.catalog_indices[visible_index] =
        catalog_index;
    s_live.catalog_generations[visible_index] = catalog_generation;

    if (visible_index + 1 > s_live.count) {
        s_live.count = visible_index + 1;
    }
}


void ui_devices_live_values_update(void)
{
    if (!s_live.owner) {
        return;
    }

    moonraker_state_t state;
    moonraker_filament_state_t filament;

    moonraker_state_snapshot(&state);
    moonraker_filament_state_snapshot(&filament);
    bool live = s_live.owner_generation == moonraker_config_generation() &&
                !printer_connection_reason(&state)[0];

    for (size_t visible = 0;
         visible < s_live.count;
         ++visible) {
        lv_obj_t *label = s_live.labels[visible];

        if (!label) {
            continue;
        }

        device_descriptor_t device;
        uint32_t generation;
        if (!live || !device_catalog_controller_get_with_generation(
                s_live.catalog_indices[visible], &device, &generation) ||
                generation != s_live.catalog_generations[visible] ||
                s_live.owner_generation != moonraker_config_generation()) {
            if (ui_value_set_text(label, ui_text("Unavailable")))
                ui_text_fit_single_line(label, UI_FONT_CAPTION);
            ui_value_set_color(label, UI_TEXT_DIM, 0);
            continue;
        }

        char value[80];
        const char *text;
        lv_color_t color = UI_TEXT_BRIGHT;
        if (format_known_live_value(
                &device,
                &state,
                &filament,
                value,
                sizeof(value))) {
            text = value;
        } else if (device.live_value_valid) {
            text = device.live_value;
        } else {
            bool expects_live_value =
                device_catalog_controller_has_live_value_source(
                    device.object_name);

            text = ui_text(expects_live_value ? "Waiting for data" : "Discovered");
            color = UI_TEXT_DIM;
        }
        if (ui_value_set_text(label, text)) ui_text_fit_single_line(label, UI_FONT_CAPTION);
        ui_value_set_color(label, color, 0);
    }
}


void ui_devices_live_values_close(void)
{
    if (s_live.owner) lv_obj_remove_event_cb(s_live.owner, live_owner_deleted);
    ui_devices_live_values_clear();
    s_live.owner = NULL;
}
