#include "moonraker_file_metadata.h"
#include "moonraker.h"
#include "printer_files.h"
#include "moonraker_command_route.h"
#include "moonraker_transport_security_controller.h"
#include "network_activity_controller.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "moonraker_websocket_json.h"
#include "moonraker_telemetry_number.h"
#include "bed_mesh_controller.h"
#include "calibration_capability_controller.h"
#include "motion_diagnostics_controller.h"
#include "device_catalog_controller.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include <limits.h>
static moonraker_state_t g_moonraker_state;
/* Published under the same lock as connection flags, including equal-value frames. */
static int64_t s_websocket_status_us;
/* Preserve source priority across partial WebSocket frames. */
static bool s_virtual_sd_progress_known = false;
/* Klipper readiness survives partial status frames until explicit recovery. */
static bool s_klipper_ready = false;
static char s_klipper_state[32] = "--";
static moonraker_exclude_state_t *g_moonraker_exclude_state = NULL;
static moonraker_filament_state_t
    *g_moonraker_filament_state = NULL;
static SemaphoreHandle_t s_state_mutex = NULL;


static void state_lock(void)
{
    if (s_state_mutex) {
        xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    }
}


static void state_unlock(void)
{
    if (s_state_mutex) {
        xSemaphoreGive(s_state_mutex);
    }
}


void moonraker_module_init(void)
{
    if (!s_state_mutex) {
        s_state_mutex = xSemaphoreCreateMutex();
    }

    bed_mesh_controller_init();

    g_moonraker_filament_state = heap_caps_calloc(
        1,
        sizeof(*g_moonraker_filament_state),
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (!g_moonraker_filament_state) {
        g_moonraker_filament_state =
            calloc(1, sizeof(*g_moonraker_filament_state));
    }

    g_moonraker_exclude_state = heap_caps_calloc(
        1,
        sizeof(*g_moonraker_exclude_state),
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (!g_moonraker_exclude_state) {
        g_moonraker_exclude_state =
            calloc(1, sizeof(*g_moonraker_exclude_state));
    }

    moonraker_state_reset();
}

#ifdef PRINTERHMI_DEMO_RUNTIME
#include "demo_mode.h"
#include "demo_files.h"
#include "printer_simulation.h"
void moonraker_state_publish_demo(const moonraker_state_t *state,const moonraker_filament_state_t *filament,const bool excluded[2])
{
    if(!demo_mode_enabled() || !state || !filament || !excluded)return;
    state_lock();g_moonraker_state=*state;
    if(g_moonraker_filament_state)*g_moonraker_filament_state=*filament;
    if(g_moonraker_exclude_state)printer_simulation_objects(g_moonraker_exclude_state,excluded);
    s_websocket_status_us=esp_timer_get_time();state_unlock();
}
#endif

static void mr_safe_copy(char *dst, size_t dst_sz, const char *src)
{
    if (!dst || dst_sz == 0) return;
    if (!src) src = "";
    size_t n = strlen(src);
    if (n >= dst_sz) n = dst_sz - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

static void klipper_readiness_set(const char *state)
{
    s_klipper_ready = state && strcmp(state, "ready") == 0;
    mr_safe_copy(s_klipper_state, sizeof(s_klipper_state), state ? state : "--");
}

static void klipper_readiness_apply(void)
{
    if (!s_klipper_ready) {
        g_moonraker_state.live_data_ok = false;
        mr_safe_copy(g_moonraker_state.printer_state,
                     sizeof(g_moonraker_state.printer_state), s_klipper_state);
    }
}

void moonraker_state_snapshot(moonraker_state_t *out)
{
    if (!out) return;

    state_lock();
    memcpy(out, &g_moonraker_state, sizeof(*out));
    state_unlock();
}


void moonraker_filament_state_snapshot(
    moonraker_filament_state_t *out)
{
    if (!out) return;

    state_lock();
    if (g_moonraker_filament_state) {
        memcpy(
            out,
            g_moonraker_filament_state,
            sizeof(*out));
    } else {
        memset(out, 0, sizeof(*out));
    }
    state_unlock();
}


void moonraker_exclude_state_snapshot(moonraker_exclude_state_t *out)
{
    if (!out) return;

    state_lock();
    if (g_moonraker_exclude_state) {
        memcpy(out, g_moonraker_exclude_state, sizeof(*out));
    } else {
        memset(out, 0, sizeof(*out));
    }
    state_unlock();
}


bool moonraker_exclude_objects_available(void)
{
    bool available = false;

    state_lock();
    if (g_moonraker_exclude_state &&
        g_moonraker_exclude_state->available) {
        for (size_t i = 0;
             i < g_moonraker_exclude_state->object_count;
             ++i) {
            if (!g_moonraker_exclude_state->objects[i].excluded) {
                available = true;
                break;
            }
        }
    }
    state_unlock();

    return available;
}


static bool print_state_is_active(const char *state)
{
    return state &&
        (strcmp(state, "printing") == 0 ||
         strcmp(state, "paused") == 0);
}


void moonraker_state_reset(void)
{
    motion_diagnostics_controller_reset();
    state_lock();
    /* Same lock order as status merge: telemetry, then Bed Mesh. */
    bed_mesh_controller_reset();
    uint32_t job_revision = g_moonraker_state.print_job_revision + 1;
    memset(&g_moonraker_state, 0, sizeof(g_moonraker_state));
    g_moonraker_state.print_job_revision = job_revision;
    s_websocket_status_us = 0;
    klipper_readiness_set("--");
    if (g_moonraker_exclude_state) {
        memset(g_moonraker_exclude_state, 0,
               sizeof(*g_moonraker_exclude_state));
    }
    if (g_moonraker_filament_state) {
        memset(
            g_moonraker_filament_state,
            0,
            sizeof(*g_moonraker_filament_state));
    }

    g_moonraker_state.chamber_temp = -999.0;
    g_moonraker_state.air_temp = -999.0;
    g_moonraker_state.humidity = -999.0;
    g_moonraker_state.heater_target = -999.0;
    g_moonraker_state.drybox_fan_speed = -999.0;
    g_moonraker_state.part_fan_speed = -1.0;
    g_moonraker_state.nozzle_temp = -999.0;
    g_moonraker_state.nozzle_target = -999.0;

    g_moonraker_state.hotend_count = 1;
    mr_safe_copy(
        g_moonraker_state.active_hotend,
        sizeof(g_moonraker_state.active_hotend),
        "extruder");
    mr_safe_copy(
        g_moonraker_state.hotends[0].object_name,
        sizeof(g_moonraker_state.hotends[0].object_name),
        "extruder");
    g_moonraker_state.hotends[0].temperature = -999.0;
    g_moonraker_state.hotends[0].target = -999.0;
    g_moonraker_state.hotends[0].active = true;

    g_moonraker_state.bed_temp = -999.0;
    g_moonraker_state.bed_target = -999.0;
    g_moonraker_state.progress = -1.0;
    g_moonraker_state.current_gcode_z = -1.0;
    s_virtual_sd_progress_known = false;
    g_moonraker_state.current_layer = -1;
    g_moonraker_state.total_layer = -1;

    g_moonraker_state.toolhead_position_valid = false;
    g_moonraker_state.toolhead_x = 0.0;
    g_moonraker_state.toolhead_y = 0.0;
    g_moonraker_state.toolhead_z = 0.0;
    g_moonraker_state.homed_axes[0] = '\0';
    g_moonraker_state.z_offset = 0.0;

    mr_safe_copy(g_moonraker_state.printer_state, sizeof(g_moonraker_state.printer_state), "--");
    mr_safe_copy(g_moonraker_state.printer_file, sizeof(g_moonraker_state.printer_file), "No file");
    state_unlock();
}


void moonraker_state_set_drybox_programs(
    int selected_program,
    int active_program)
{
    state_lock();
    g_moonraker_state.drybox_selected_program = selected_program;
    g_moonraker_state.drybox_active_program = active_program;
    state_unlock();
}


void moonraker_state_set_connection(
    bool live_data_ok,
    bool moonraker_ok)
{
    state_lock();
    if (g_moonraker_state.live_data_ok && (!live_data_ok || !moonraker_ok)) {
        ++g_moonraker_state.print_job_revision;
        g_moonraker_state.estimate_sample = (print_estimate_sample_t){0};
    }
    g_moonraker_state.live_data_ok = live_data_ok;
    g_moonraker_state.moonraker_ok = moonraker_ok;
    if (!moonraker_ok) s_websocket_status_us = 0;
    state_unlock();
}


void moonraker_state_expire_websocket(int64_t maximum_age_us, bool transport_connected)
{
    /* A status callback can publish after the runtime's earlier freshness probe.
     * Recheck its timestamp while holding the publication lock before expiring. */
    state_lock();
    int64_t now = esp_timer_get_time();
    if (maximum_age_us <= 0 || s_websocket_status_us <= 0 ||
        now < s_websocket_status_us || now - s_websocket_status_us > maximum_age_us) {
        if (g_moonraker_state.live_data_ok) ++g_moonraker_state.print_job_revision;
        g_moonraker_state.estimate_sample = (print_estimate_sample_t){0};
        g_moonraker_state.live_data_ok = false;
        /* Preserve established reachability during a status gap on the
         * current socket. A stale transport read cannot promote a loss. */
        if (!transport_connected) g_moonraker_state.moonraker_ok = false;
    }
    state_unlock();
}


void moonraker_state_configure_capabilities(
    const moonraker_capabilities_t *capabilities)
{
    if (!capabilities) {
        return;
    }

    state_lock();
    g_moonraker_state.capabilities =
        *capabilities;
    state_unlock();
}


void moonraker_filament_state_configure(
    const char names[][MOONRAKER_FILAMENT_SENSOR_NAME_MAX],
    size_t count,
    size_t total_count)
{
    if (count > MOONRAKER_MAX_FILAMENT_SENSORS) {
        count = MOONRAKER_MAX_FILAMENT_SENSORS;
    }

    state_lock();

    if (g_moonraker_filament_state) {
        memset(
            g_moonraker_filament_state,
            0,
            sizeof(*g_moonraker_filament_state));

        g_moonraker_filament_state->discovered = true;
        g_moonraker_filament_state->total_count =
            total_count;
        g_moonraker_filament_state->sensor_count =
            count;
        g_moonraker_filament_state->truncated =
            total_count > count;

        for (size_t i = 0; i < count; ++i) {
            moonraker_filament_sensor_t *sensor =
                &g_moonraker_filament_state->sensors[i];

            mr_safe_copy(
                sensor->object_name,
                sizeof(sensor->object_name),
                names ? names[i] : "");

            /*
             * Klipper normally publishes enabled in the first response.
             * Treat a missing field as enabled until told otherwise.
             */
            sensor->enabled = true;
        }
    }

    state_unlock();
}


moonraker_filament_status_t moonraker_filament_state_status(
    const moonraker_filament_state_t *state,
    size_t *present_out,
    size_t *enabled_out)
{
    if (present_out) *present_out = 0;
    if (enabled_out) *enabled_out = 0;

    if (!state || !state->discovered) {
        return MOONRAKER_FILAMENT_UNKNOWN;
    }

    if (state->total_count == 0) {
        return MOONRAKER_FILAMENT_ABSENT;
    }

    size_t present = 0;
    size_t enabled = 0;
    size_t known = 0;
    bool runout = false;

    for (size_t i = 0; i < state->sensor_count; ++i) {
        const moonraker_filament_sensor_t *sensor =
            &state->sensors[i];

        if (!sensor->enabled) {
            continue;
        }

        ++enabled;

        if (!sensor->status_known) {
            continue;
        }

        ++known;

        if (sensor->filament_detected) {
            ++present;
        } else {
            runout = true;
        }
    }

    if (present_out) *present_out = present;
    if (enabled_out) *enabled_out = enabled;

    if (runout) {
        return MOONRAKER_FILAMENT_RUNOUT;
    }

    if (enabled == 0 && state->sensor_count > 0) {
        return MOONRAKER_FILAMENT_DISABLED;
    }

    if (state->truncated || known < enabled) {
        return MOONRAKER_FILAMENT_CHECKING;
    }

    return MOONRAKER_FILAMENT_READY;
}


void moonraker_state_configure_hotends(
    const char names[][MOONRAKER_HOTEND_NAME_MAX],
    size_t count)
{
    if (!names || count == 0) {
        return;
    }

    if (count > MOONRAKER_MAX_HOTENDS) {
        count = MOONRAKER_MAX_HOTENDS;
    }

    state_lock();

    memset(
        g_moonraker_state.hotends,
        0,
        sizeof(g_moonraker_state.hotends));

    g_moonraker_state.hotend_count = count;

    for (size_t i = 0; i < count; ++i) {
        mr_safe_copy(
            g_moonraker_state.hotends[i].object_name,
            sizeof(g_moonraker_state.hotends[i].object_name),
            names[i]);

        g_moonraker_state.hotends[i].temperature = -999.0;
        g_moonraker_state.hotends[i].target = -999.0;
    }

    bool active_found = false;

    for (size_t i = 0; i < count; ++i) {
        bool active =
            strcmp(
                g_moonraker_state.hotends[i].object_name,
                g_moonraker_state.active_hotend) == 0;

        g_moonraker_state.hotends[i].active = active;
        active_found = active_found || active;
    }

    if (!active_found) {
        mr_safe_copy(
            g_moonraker_state.active_hotend,
            sizeof(g_moonraker_state.active_hotend),
            g_moonraker_state.hotends[0].object_name);

        g_moonraker_state.hotends[0].active = true;
    }

    state_unlock();
}


void moonraker_state_publish_http_fallback(
    const moonraker_http_fallback_update_t *update)
{
    if (!update) return;

    state_lock();
    bool was_active = print_state_is_active(g_moonraker_state.printer_state);
    bool active = print_state_is_active(update->printer_state);
    if (was_active != active ||
        (active && update->printer_file &&
         strcmp(update->printer_file, g_moonraker_state.printer_file)) ||
        (g_moonraker_state.live_data_ok && !update->live_data_ok))
        ++g_moonraker_state.print_job_revision;

    g_moonraker_state.chamber_temp = update->chamber_temp;
    g_moonraker_state.air_temp = update->air_temp;
    g_moonraker_state.humidity = update->humidity;
    g_moonraker_state.heater_target = update->heater_target;
    g_moonraker_state.heater_on = update->heater_on;
    g_moonraker_state.drybox_fan_speed = update->drybox_fan_speed;
    g_moonraker_state.part_fan_speed = update->part_fan_speed;
    g_moonraker_state.speed_factor = update->speed_factor;
    g_moonraker_state.flow_factor = update->flow_factor;
    g_moonraker_state.live_velocity = update->live_velocity;
    g_moonraker_state.live_flow = update->live_flow;
    g_moonraker_state.nozzle_temp = update->nozzle_temp;
    g_moonraker_state.nozzle_target = update->nozzle_target;

    if (update->live_data_ok && update->hotends && update->hotend_count > 0) {
        size_t count = update->hotend_count;
        if (count > MOONRAKER_MAX_HOTENDS) count = MOONRAKER_MAX_HOTENDS;
        memcpy(g_moonraker_state.hotends, update->hotends, count * sizeof(*update->hotends));
        g_moonraker_state.hotend_count = count;
        for (size_t i = 0; i < count; ++i) {
            const moonraker_hotend_t *hotend = &g_moonraker_state.hotends[i];
            if (!hotend->active) continue;
            mr_safe_copy(g_moonraker_state.active_hotend, sizeof(g_moonraker_state.active_hotend),
                hotend->object_name);
            g_moonraker_state.nozzle_temp = hotend->temperature;
            g_moonraker_state.nozzle_target = hotend->target;
            break;
        }
    } else {
        for (size_t i = 0; i < g_moonraker_state.hotend_count; ++i) {
            moonraker_hotend_t *hotend = &g_moonraker_state.hotends[i];
            hotend->temperature = -999.0;
            hotend->target = -999.0;
        }
    }

    g_moonraker_state.bed_temp = update->bed_temp;
    g_moonraker_state.bed_target = update->bed_target;
    g_moonraker_state.progress = update->progress;
    g_moonraker_state.estimate_sample = update->estimate_sample;
    g_moonraker_state.current_gcode_z = update->current_gcode_z;
    s_virtual_sd_progress_known = update->progress_from_virtual_sdcard;
    g_moonraker_state.print_duration = update->print_duration;
    g_moonraker_state.current_layer = update->current_layer;
    g_moonraker_state.total_layer = update->total_layer;
    klipper_readiness_set(update->live_data_ok ? "ready" : update->printer_state);
    g_moonraker_state.live_data_ok = update->live_data_ok;
    g_moonraker_state.moonraker_ok = update->moonraker_ok;

    mr_safe_copy(
        g_moonraker_state.printer_state,
        sizeof(g_moonraker_state.printer_state),
        update->printer_state);
    mr_safe_copy(
        g_moonraker_state.printer_file,
        sizeof(g_moonraker_state.printer_file),
        update->printer_file);
    state_unlock();
}


static cJSON *json_status_object(cJSON *root)
{
    cJSON *method = cJSON_GetObjectItemCaseSensitive(root, "method");

    if (cJSON_IsString(method) && method->valuestring &&
        strcmp(method->valuestring, "notify_status_update") == 0) {
        cJSON *params = cJSON_GetObjectItemCaseSensitive(root, "params");
        return cJSON_IsArray(params)
            ? cJSON_GetArrayItem(params, 0)
            : NULL;
    }

    cJSON *result = cJSON_GetObjectItemCaseSensitive(root, "result");
    return cJSON_IsObject(result)
        ? cJSON_GetObjectItemCaseSensitive(result, "status")
        : NULL;
}


static bool json_number(
    cJSON *object,
    const char *name,
    double *out)
{
    cJSON *item = cJSON_IsObject(object)
        ? cJSON_GetObjectItemCaseSensitive(object, name)
        : NULL;

    return out && moonraker_telemetry_number(item, 1.0, out);
}


/* Called with state_lock held before merging a new print context. */
static void reset_print_job_locked(void)
{
    g_moonraker_state.progress = 0.0;
    g_moonraker_state.estimate_sample = (print_estimate_sample_t){0};
    g_moonraker_state.current_gcode_z = -1.0;
    g_moonraker_state.print_duration = 0.0;
    g_moonraker_state.current_layer = -1;
    g_moonraker_state.total_layer = -1;
}


static bool json_xy_array(
    cJSON *array,
    moonraker_exclude_point_t *out)
{
    if (!cJSON_IsArray(array) || !out ||
        cJSON_GetArraySize(array) < 2) {
        return false;
    }

    cJSON *x = cJSON_GetArrayItem(array, 0);
    cJSON *y = cJSON_GetArrayItem(array, 1);
    if (!moonraker_telemetry_number(x, 1.0, NULL) ||
        !moonraker_telemetry_number(y, 1.0, NULL)) {
        return false;
    }

    out->x = x->valuedouble;
    out->y = y->valuedouble;
    return true;
}


static moonraker_exclude_object_t *find_exclude_object_locked(
    const char *name)
{
    if (!g_moonraker_exclude_state || !name || !name[0]) {
        return NULL;
    }

    for (size_t i = 0;
         i < g_moonraker_exclude_state->object_count;
         ++i) {
        moonraker_exclude_object_t *object =
            &g_moonraker_exclude_state->objects[i];

        if (strcmp(name, object->name) == 0) {
            return object;
        }
    }

    return NULL;
}


static void refresh_exclude_flags_locked(void)
{
    if (!g_moonraker_exclude_state) return;

    for (size_t i = 0;
         i < g_moonraker_exclude_state->object_count;
         ++i) {
        moonraker_exclude_object_t *object =
            &g_moonraker_exclude_state->objects[i];

        object->current =
            g_moonraker_exclude_state->current_object[0] &&
            strcmp(object->name,
                   g_moonraker_exclude_state->current_object) == 0;
    }
}


static void merge_exclude_object_locked(cJSON *exclude_object)
{
    if (!g_moonraker_exclude_state) return;

    g_moonraker_exclude_state->available = true;

    cJSON *objects = cJSON_GetObjectItemCaseSensitive(
        exclude_object, "objects");

    if (cJSON_IsArray(objects)) {
        memset(g_moonraker_exclude_state->objects, 0,
               sizeof(g_moonraker_exclude_state->objects));
        g_moonraker_exclude_state->object_count = 0;
        g_moonraker_exclude_state->truncated = false;
        g_moonraker_exclude_state->current_object[0] = '\0';

        int count = cJSON_GetArraySize(objects);
        if (count > MOONRAKER_EXCLUDE_MAX_OBJECTS) {
            g_moonraker_exclude_state->truncated = true;
            count = MOONRAKER_EXCLUDE_MAX_OBJECTS;
        }

        for (int i = 0; i < count; ++i) {
            cJSON *definition = cJSON_GetArrayItem(objects, i);
            cJSON *name = cJSON_IsObject(definition)
                ? cJSON_GetObjectItemCaseSensitive(definition, "name")
                : NULL;

            if (!cJSON_IsString(name) || !name->valuestring ||
                !name->valuestring[0] ||
                strlen(name->valuestring) >= MOONRAKER_EXCLUDE_NAME_MAX) {
                continue;
            }

            moonraker_exclude_object_t *destination =
                &g_moonraker_exclude_state->objects
                    [g_moonraker_exclude_state->object_count++];

            mr_safe_copy(destination->name,
                         sizeof(destination->name),
                         name->valuestring);

            cJSON *center = cJSON_GetObjectItemCaseSensitive(
                definition, "center");
            destination->has_center =
                json_xy_array(center, &destination->center);

            cJSON *polygon = cJSON_GetObjectItemCaseSensitive(
                definition, "polygon");
            if (cJSON_IsArray(polygon)) {
                int point_count = cJSON_GetArraySize(polygon);
                if (point_count > MOONRAKER_EXCLUDE_MAX_POLYGON_POINTS) {
                    point_count = MOONRAKER_EXCLUDE_MAX_POLYGON_POINTS;
                    g_moonraker_exclude_state->truncated = true;
                }

                for (int point_index = 0;
                     point_index < point_count;
                     ++point_index) {
                    cJSON *point = cJSON_GetArrayItem(
                        polygon, point_index);
                    if (json_xy_array(
                            point,
                            &destination->polygon
                                [destination->polygon_count])) {
                        ++destination->polygon_count;
                    }
                }
            }
        }
    }

    cJSON *excluded = cJSON_GetObjectItemCaseSensitive(
        exclude_object, "excluded_objects");

    if (cJSON_IsArray(excluded)) {
        for (size_t i = 0;
             i < g_moonraker_exclude_state->object_count;
             ++i) {
            g_moonraker_exclude_state->objects[i].excluded = false;
        }

        int count = cJSON_GetArraySize(excluded);
        if (count > MOONRAKER_EXCLUDE_MAX_OBJECTS) {
            g_moonraker_exclude_state->truncated = true;
            count = MOONRAKER_EXCLUDE_MAX_OBJECTS;
        }

        for (int i = 0; i < count; ++i) {
            cJSON *name = cJSON_GetArrayItem(excluded, i);
            if (!cJSON_IsString(name) || !name->valuestring ||
                !name->valuestring[0] ||
                strlen(name->valuestring) >= MOONRAKER_EXCLUDE_NAME_MAX) {
                continue;
            }

            moonraker_exclude_object_t *object =
                find_exclude_object_locked(name->valuestring);
            if (object) {
                object->excluded = true;
            }
        }
    }

    cJSON *current = cJSON_GetObjectItemCaseSensitive(
        exclude_object, "current_object");

    if (cJSON_IsString(current) && current->valuestring) {
        mr_safe_copy(g_moonraker_exclude_state->current_object,
                     sizeof(g_moonraker_exclude_state->current_object),
                     current->valuestring);
    } else if (cJSON_IsNull(current)) {
        g_moonraker_exclude_state->current_object[0] = '\0';
    }

    refresh_exclude_flags_locked();
}


moonraker_websocket_message_t moonraker_state_merge_websocket_json(
    const char *json,
    size_t length)
{
    if (!json || length == 0) {
        return MOONRAKER_WEBSOCKET_MESSAGE_IGNORED;
    }

    cJSON *root = moonraker_websocket_parse_object(json, length);
    if (!root) return MOONRAKER_WEBSOCKET_MESSAGE_IGNORED;

    cJSON *method = cJSON_GetObjectItemCaseSensitive(root, "method");
    const char *method_name =
        cJSON_IsString(method) ? method->valuestring : NULL;

    if (method_name &&
        strcmp(method_name, "notify_filelist_changed") == 0) {
        cJSON_Delete(root);
        return MOONRAKER_WEBSOCKET_MESSAGE_FILELIST_CHANGED;
    }

    moonraker_websocket_message_t lifecycle =
        MOONRAKER_WEBSOCKET_MESSAGE_IGNORED;

    if (method_name && strcmp(method_name, "notify_klippy_ready") == 0) {
        lifecycle = MOONRAKER_WEBSOCKET_MESSAGE_KLIPPY_READY;
    } else if (method_name &&
               strcmp(method_name, "notify_klippy_shutdown") == 0) {
        lifecycle = MOONRAKER_WEBSOCKET_MESSAGE_KLIPPY_SHUTDOWN;
    } else if (method_name &&
               strcmp(method_name, "notify_klippy_disconnected") == 0) {
        lifecycle = MOONRAKER_WEBSOCKET_MESSAGE_KLIPPY_DISCONNECTED;
    }

    if (lifecycle != MOONRAKER_WEBSOCKET_MESSAGE_IGNORED) {
        state_lock();
        ++g_moonraker_state.print_job_revision;
        g_moonraker_state.estimate_sample = (print_estimate_sample_t){0};
        s_websocket_status_us = lifecycle == MOONRAKER_WEBSOCKET_MESSAGE_KLIPPY_DISCONNECTED
            ? 0 : esp_timer_get_time();

        if (g_moonraker_exclude_state) {
            memset(g_moonraker_exclude_state, 0,
                   sizeof(*g_moonraker_exclude_state));
        }

        if (lifecycle == MOONRAKER_WEBSOCKET_MESSAGE_KLIPPY_READY) {
            klipper_readiness_set("ready");
            g_moonraker_state.live_data_ok = false;
            g_moonraker_state.moonraker_ok = true;
            mr_safe_copy(
                g_moonraker_state.printer_state,
                sizeof(g_moonraker_state.printer_state),
                "--");
        } else if (lifecycle ==
                   MOONRAKER_WEBSOCKET_MESSAGE_KLIPPY_SHUTDOWN) {
            klipper_readiness_set("shutdown");
            g_moonraker_state.live_data_ok = false;
            g_moonraker_state.moonraker_ok = true;
            mr_safe_copy(
                g_moonraker_state.printer_state,
                sizeof(g_moonraker_state.printer_state),
                "shutdown");
        } else {
            klipper_readiness_set("disconnected");
            g_moonraker_state.live_data_ok = false;
            /* The lifecycle event itself arrived from Moonraker. */
            g_moonraker_state.moonraker_ok = true;
            mr_safe_copy(
                g_moonraker_state.printer_state,
                sizeof(g_moonraker_state.printer_state),
                "disconnected");
        }

        state_unlock();
        cJSON_Delete(root);
        return lifecycle;
    }

    cJSON *status = json_status_object(root);
    if (!cJSON_IsObject(status)) {
        cJSON_Delete(root);
        return MOONRAKER_WEBSOCKET_MESSAGE_IGNORED;
    }

    int updates =
        device_catalog_controller_merge_status(status)
            ? 1
            : 0;

    if (motion_diagnostics_controller_merge_status(status)) ++updates;
    if (calibration_capability_controller_merge_status(status)) {
        ++updates;
    }
    double value = 0.0;

    state_lock();

    cJSON *webhooks = cJSON_GetObjectItemCaseSensitive(status, "webhooks");
    cJSON *klipper_state = cJSON_GetObjectItemCaseSensitive(webhooks, "state");
    if (cJSON_IsString(klipper_state) && klipper_state->valuestring) {
        klipper_readiness_set(klipper_state->valuestring);
        if (!s_klipper_ready && g_moonraker_state.live_data_ok)
            ++g_moonraker_state.print_job_revision;
        ++updates;
    }

    /*
     * Status updates can be partial.  When a new job enters PRINTING
     * (or PAUSED), never let its first frame inherit progress/layer
     * values from the previous job while Moonraker fills those fields.
     * A changed filename also identifies a new job when a fast restart
     * does not publish an intermediate standby state.
     */
    cJSON *incoming_print_stats =
        cJSON_GetObjectItemCaseSensitive(status, "print_stats");
    cJSON *incoming_state = cJSON_IsObject(incoming_print_stats)
        ? cJSON_GetObjectItemCaseSensitive(
            incoming_print_stats, "state")
        : NULL;
    cJSON *incoming_filename = cJSON_IsObject(incoming_print_stats)
        ? cJSON_GetObjectItemCaseSensitive(
            incoming_print_stats, "filename")
        : NULL;

    const char *next_state =
        cJSON_IsString(incoming_state)
            ? incoming_state->valuestring
            : NULL;
    const char *next_filename =
        cJSON_IsString(incoming_filename)
            ? incoming_filename->valuestring
            : NULL;

    bool next_active = print_state_is_active(next_state ? next_state : g_moonraker_state.printer_state);
    bool previous_active = print_state_is_active(
        g_moonraker_state.printer_state);
    bool filename_changed =
        next_filename && next_filename[0] &&
        strcmp(next_filename, g_moonraker_state.printer_file) != 0;

    bool job_context_changed =
        (next_active && (!previous_active || filename_changed)) ||
        (!next_active && previous_active && next_state);

    if (job_context_changed) {
        ++g_moonraker_state.print_job_revision;
        reset_print_job_locked();
    }

    cJSON *exclude_object = cJSON_GetObjectItemCaseSensitive(
        status, "exclude_object");
    if (cJSON_IsObject(exclude_object)) {
        merge_exclude_object_locked(exclude_object);
        ++updates;
    }

    if (bed_mesh_controller_merge_status(status)) {
        ++updates;
    }

    cJSON *toolhead = cJSON_GetObjectItemCaseSensitive(
        status, "toolhead");

    cJSON *active_extruder = cJSON_IsObject(toolhead)
        ? cJSON_GetObjectItemCaseSensitive(toolhead, "extruder")
        : NULL;

    if (cJSON_IsString(active_extruder) &&
        active_extruder->valuestring) {
        mr_safe_copy(
            g_moonraker_state.active_hotend,
            sizeof(g_moonraker_state.active_hotend),
            active_extruder->valuestring);
        ++updates;
    }

    if (cJSON_IsObject(toolhead)) {
        cJSON *position = cJSON_GetObjectItemCaseSensitive(
            toolhead,
            "position");

        if (cJSON_IsArray(position) &&
            cJSON_GetArraySize(position) >= 3) {
            cJSON *x = cJSON_GetArrayItem(position, 0);
            cJSON *y = cJSON_GetArrayItem(position, 1);
            cJSON *z = cJSON_GetArrayItem(position, 2);

            if (moonraker_telemetry_number(x, 1.0, NULL) &&
                moonraker_telemetry_number(y, 1.0, NULL) &&
                moonraker_telemetry_number(z, 1.0, NULL)) {
                g_moonraker_state.toolhead_x = x->valuedouble;
                g_moonraker_state.toolhead_y = y->valuedouble;
                g_moonraker_state.toolhead_z = z->valuedouble;
                g_moonraker_state.toolhead_position_valid = true;
                ++updates;
            }
        }

        cJSON *homed_axes = cJSON_GetObjectItemCaseSensitive(
            toolhead,
            "homed_axes");

        if (cJSON_IsString(homed_axes) &&
            homed_axes->valuestring) {
            mr_safe_copy(
                g_moonraker_state.homed_axes,
                sizeof(g_moonraker_state.homed_axes),
                homed_axes->valuestring);
            ++updates;
        }
    }

    if (cJSON_IsObject(toolhead) && g_moonraker_exclude_state) {
        moonraker_exclude_point_t minimum;
        moonraker_exclude_point_t maximum;
        cJSON *axis_minimum = cJSON_GetObjectItemCaseSensitive(
            toolhead, "axis_minimum");
        cJSON *axis_maximum = cJSON_GetObjectItemCaseSensitive(
            toolhead, "axis_maximum");

        if (json_xy_array(axis_minimum, &minimum) &&
            json_xy_array(axis_maximum, &maximum) &&
            maximum.x > minimum.x && maximum.y > minimum.y) {
            g_moonraker_exclude_state->bed_min_x = minimum.x;
            g_moonraker_exclude_state->bed_min_y = minimum.y;
            g_moonraker_exclude_state->bed_max_x = maximum.x;
            g_moonraker_exclude_state->bed_max_y = maximum.y;
            g_moonraker_exclude_state->bed_bounds_valid = true;
            ++updates;
        }
    }

    cJSON *gcode_move = cJSON_GetObjectItemCaseSensitive(
        status,
        "gcode_move");

    if (cJSON_IsObject(gcode_move)) {
        cJSON *position = cJSON_GetObjectItemCaseSensitive(gcode_move, "gcode_position");
        if (position) {
            cJSON *z = cJSON_GetArrayItem(position, 2);
            g_moonraker_state.current_gcode_z =
                moonraker_telemetry_number(z, 1.0, NULL)
                    ? z->valuedouble : -1.0;
            ++updates;
        }
        cJSON *homing_origin = cJSON_GetObjectItemCaseSensitive(
            gcode_move,
            "homing_origin");

        if (cJSON_IsArray(homing_origin) &&
            cJSON_GetArraySize(homing_origin) >= 3) {
            cJSON *z_origin = cJSON_GetArrayItem(homing_origin, 2);

            if (moonraker_telemetry_number(z_origin, 1.0, NULL)) {
                g_moonraker_state.z_offset = z_origin->valuedouble;
                ++updates;
            }
        }
    }

#define MERGE_NUMBER(object_name, field_name, destination, scale) do { \
    const cJSON *object = cJSON_GetObjectItemCaseSensitive(status, object_name); \
    const cJSON *field = cJSON_GetObjectItemCaseSensitive(object, field_name); \
    if (moonraker_telemetry_number(field, scale, &value)) { \
        g_moonraker_state.destination = value; \
        ++updates; \
    } \
} while (0)

    if (moonraker_sensor_temperature_update(
            cJSON_GetObjectItemCaseSensitive(status, "temperature_sensor drybox_center"),
            &g_moonraker_state.chamber_temp)) {
        ++updates;
    }
    MERGE_NUMBER("sht3x drybox_env", "temperature", air_temp, 1.0);
    MERGE_NUMBER("sht3x drybox_env", "humidity", humidity, 1.0);
    MERGE_NUMBER("heater_generic drybox_heater", "target", heater_target, 1.0);
    MERGE_NUMBER("fan_generic drybox_fan", "speed", drybox_fan_speed, 100.0);
    MERGE_NUMBER("fan", "speed", part_fan_speed, 100.0);
    MERGE_NUMBER("gcode_move", "speed_factor", speed_factor, 100.0);
    MERGE_NUMBER("gcode_move", "extrude_factor", flow_factor, 100.0);
    MERGE_NUMBER("motion_report", "live_velocity", live_velocity, 1.0);

    /*
     * Klipper reports live_extruder_velocity as linear filament speed
     * in mm/s. Convert it to volumetric flow so the WebSocket path
     * matches the existing HTTP fallback and the UI mm3/s label.
     *
     * Standard 1.75 mm filament:
     *     area = pi * (1.75 / 2)^2 = 2.405281875 mm2
     */
    cJSON *motion_report = cJSON_GetObjectItemCaseSensitive(
        status,
        "motion_report");

    const cJSON *extruder_velocity =
        cJSON_GetObjectItemCaseSensitive(motion_report, "live_extruder_velocity");
    if (moonraker_telemetry_number(extruder_velocity, 2.405281875, &value)) {
        g_moonraker_state.live_flow = fabs(value) < 0.01 ? 0.0 : fabs(value);
        ++updates;
    }

    MERGE_NUMBER("heater_bed", "temperature", bed_temp, 1.0);
    MERGE_NUMBER("heater_bed", "target", bed_target, 1.0);

    /* virtual_sdcard is the actual file-position completion value.
     * display_status is only the M73/slicer compatibility fallback and
     * can retain the previous job's percentage at a new print start. */
    cJSON *virtual_sdcard = cJSON_GetObjectItemCaseSensitive(
        status, "virtual_sdcard");
    print_estimate_sample_t *sample = &g_moonraker_state.estimate_sample;
    cJSON *display_status = cJSON_GetObjectItemCaseSensitive(status, "display_status");
    cJSON *estimate_stats = cJSON_GetObjectItemCaseSensitive(status, "print_stats");
    if (json_number(virtual_sdcard, "file_position", &value) && value >= 0) {
        sample->file_position = value;
        sample->position_valid = true;
        ++updates;
    }
    if (json_number(estimate_stats, "filament_used", &value) && value >= 0) {
        sample->filament_used = value;
        sample->filament_valid = true;
        ++updates;
    }
    if (json_number(display_status, "progress", &value) && value >= 0 && value <= 1) {
        sample->slicer_progress = value;
        sample->slicer_valid = true;
        ++updates;
    }
    if (json_number(virtual_sdcard, "progress", &value) && isfinite(value)) {
        g_moonraker_state.progress = fmin(1.0, fmax(0.0, value));
        sample->file_progress = value;
        sample->file_valid = value >= 0 && value <= 1;
        s_virtual_sd_progress_known = true;
        ++updates;
    } else if (!s_virtual_sd_progress_known) {
        if (json_number(display_status, "progress", &value) && isfinite(value)) {
            g_moonraker_state.progress = fmin(1.0, fmax(0.0, value));
            ++updates;
        }
    }

    MERGE_NUMBER("print_stats", "print_duration", print_duration, 1.0);

#undef MERGE_NUMBER

    for (size_t i = 0;
         i < g_moonraker_state.hotend_count;
         ++i) {
        moonraker_hotend_t *hotend =
            &g_moonraker_state.hotends[i];

        cJSON *object = cJSON_GetObjectItemCaseSensitive(
            status,
            hotend->object_name);

        bool active =
            strcmp(
                hotend->object_name,
                g_moonraker_state.active_hotend) == 0;

        hotend->active = active;

        if (json_number(object, "temperature", &value)) {
            hotend->temperature = value;
            ++updates;
        }

        if (json_number(object, "target", &value)) {
            hotend->target = value;
            ++updates;
        }

        if (active) {
            g_moonraker_state.nozzle_temp =
                hotend->temperature;
            g_moonraker_state.nozzle_target =
                hotend->target;
        }
    }

    if (g_moonraker_filament_state) {
        for (size_t i = 0;
             i < g_moonraker_filament_state->sensor_count;
             ++i) {
            moonraker_filament_sensor_t *sensor =
                &g_moonraker_filament_state->sensors[i];

            cJSON *object =
                cJSON_GetObjectItemCaseSensitive(
                    status,
                    sensor->object_name);

            if (!cJSON_IsObject(object)) {
                continue;
            }

            cJSON *enabled =
                cJSON_GetObjectItemCaseSensitive(
                    object,
                    "enabled");

            if (cJSON_IsBool(enabled)) {
                sensor->enabled =
                    cJSON_IsTrue(enabled);
                ++updates;
            }

            cJSON *detected =
                cJSON_GetObjectItemCaseSensitive(
                    object,
                    "filament_detected");

            if (cJSON_IsBool(detected)) {
                sensor->filament_detected =
                    cJSON_IsTrue(detected);
                sensor->status_known = true;
                ++updates;
            }
        }
    }

    cJSON *heater = cJSON_GetObjectItemCaseSensitive(
        status, "heater_generic drybox_heater");
    if (json_number(heater, "power", &value)) {
        g_moonraker_state.heater_on = value > 0.01;
        ++updates;
    }

    cJSON *macro = cJSON_GetObjectItemCaseSensitive(
        status, "gcode_macro DRYBOX_VARS");
    if (json_number(macro, "selected_program", &value) && moonraker_drybox_program(value, 2)) {
        g_moonraker_state.drybox_selected_program = (int)value;
        ++updates;
    }
    if (json_number(macro, "active_program", &value) && moonraker_drybox_program(value, 3)) {
        g_moonraker_state.drybox_active_program = (int)value;
        ++updates;
    }

    cJSON *print_stats = cJSON_GetObjectItemCaseSensitive(
        status, "print_stats");
    cJSON *state = cJSON_IsObject(print_stats)
        ? cJSON_GetObjectItemCaseSensitive(print_stats, "state")
        : NULL;
    cJSON *filename = cJSON_IsObject(print_stats)
        ? cJSON_GetObjectItemCaseSensitive(print_stats, "filename")
        : NULL;

    if (cJSON_IsString(state) && state->valuestring) {
        mr_safe_copy(
            g_moonraker_state.printer_state,
            sizeof(g_moonraker_state.printer_state),
            state->valuestring);
        ++updates;
    }

    if (cJSON_IsString(filename) && filename->valuestring) {
        mr_safe_copy(
            g_moonraker_state.printer_file,
            sizeof(g_moonraker_state.printer_file),
            filename->valuestring[0] ? filename->valuestring : "No file");
        ++updates;
    }

    cJSON *info = cJSON_IsObject(print_stats)
        ? cJSON_GetObjectItemCaseSensitive(print_stats, "info")
        : NULL;

    /* Omitted fields in a partial update retain their values; explicit null
     * clears them. reset_print_job_locked() already clears a previous job
     * before this frame is merged, so accept valid first-frame reports. */
    cJSON *current_layer = cJSON_GetObjectItemCaseSensitive(info, "current_layer");
    cJSON *total_layer = cJSON_GetObjectItemCaseSensitive(info, "total_layer");
    if (current_layer) {
        g_moonraker_state.current_layer =
            cJSON_IsNumber(current_layer) && current_layer->valuedouble >= 0.0 &&
            current_layer->valuedouble <= 2147483646.0
                ? (int)(current_layer->valuedouble + 0.5) : -1;
        ++updates;
    }
    if (total_layer) {
        g_moonraker_state.total_layer =
            cJSON_IsNumber(total_layer) && total_layer->valuedouble > 0.0 &&
            total_layer->valuedouble <= 2147483646.0
                ? (int)(total_layer->valuedouble + 0.5) : -1;
        ++updates;
    }

    if (updates > 0) {
        s_websocket_status_us = esp_timer_get_time();
        g_moonraker_state.live_data_ok = true;
        g_moonraker_state.moonraker_ok = true;
    }

    klipper_readiness_apply();
    state_unlock();
    cJSON_Delete(root);
    return updates > 0
        ? MOONRAKER_WEBSOCKET_MESSAGE_STATUS
        : MOONRAKER_WEBSOCKET_MESSAGE_IGNORED;
}


bool moonraker_find_thumbnail_path(const char *json, const char *file, char *out, size_t out_sz)
{
    return moonraker_metadata_thumbnail_path(json, file, 0, out, out_sz);
}

esp_err_t moonraker_http_event_handler(esp_http_client_event_t *evt)
{
    http_capture_t *cap = (http_capture_t *)evt->user_data;

    if (evt->event_id == HTTP_EVENT_ON_DATA && cap && evt->data && evt->data_len > 0) {
        int room = cap->cap - cap->len - 1;
        int copy = evt->data_len < room ? evt->data_len : room;
        if (copy < evt->data_len) cap->overflowed = true;
        if (copy > 0) {
            memcpy(cap->buf + cap->len, evt->data, copy);
            cap->len += copy;
            cap->buf[cap->len] = 0;
        }
    }

    return ESP_OK;
}

static bool moonraker_http_get_raw(
    const char *host,
    int port,
    const char *api_key,
    const char *path,
    int timeout_ms,
    uint8_t *buffer,
    size_t buffer_size,
    size_t *captured_size,
    int *http_code,
    esp_err_t *err_out,
    bool exclusive_owned)
{
    if (captured_size) {
        *captured_size = 0;
    }

    if (http_code) {
        *http_code = 0;
    }

    if (err_out) {
        *err_out = ESP_FAIL;
    }

    if (!host ||
        !host[0] ||
        port <= 0 ||
        !path ||
        path[0] != '/' ||
        !buffer ||
        buffer_size < 2 ||
        buffer_size > INT_MAX) {
        if (err_out) {
            *err_out = ESP_ERR_INVALID_ARG;
        }

        return false;
    }

    buffer[0] = 0;

    char url[1024];

    const char *ca_pem = NULL;
    int url_len = moonraker_transport_security_build_http_url_for_endpoint(
        host, port, path, url, sizeof(url), &ca_pem) ? (int)strlen(url) : -1;

    if (url_len < 0 || (size_t)url_len >= sizeof(url)) {
        if (err_out) {
            *err_out = ESP_ERR_INVALID_SIZE;
        }

        return false;
    }

    http_capture_t cap = {
        .buf = (char *)buffer,
        .len = 0,
        .cap = (int)buffer_size,
    };

    esp_http_client_config_t config = {
        /* API credentials and commands must stay on the selected endpoint. */
        .disable_auto_redirect = true,
        .url = url,
        .cert_pem = ca_pem,
        .method = HTTP_METHOD_GET,
        .timeout_ms = timeout_ms,
        .event_handler = moonraker_http_event_handler,
        .user_data = &cap,
    };

    esp_http_client_handle_t client =
        esp_http_client_init(&config);

    if (!client) {
        if (err_out) {
            *err_out = ESP_FAIL;
        }

        return false;
    }

    if (api_key && api_key[0]) {
        esp_err_t setup_error = esp_http_client_set_header(
            client, "X-Api-Key", api_key);
        if (setup_error != ESP_OK) {
            esp_http_client_cleanup(client);
            if (err_out) *err_out = setup_error;
            return false;
        }
    }

    if (!exclusive_owned) {
        if (!network_activity_controller_try_begin_shared()) {
            esp_http_client_cleanup(client);
            if (err_out) *err_out = ESP_ERR_INVALID_STATE;
            return false;
        }
    }

    esp_err_t err = esp_http_client_perform(client);
    if (!exclusive_owned) {
        network_activity_controller_end_shared();
    }

    int code =
        esp_http_client_get_status_code(client);

    esp_http_client_cleanup(client);

    if (captured_size) {
        if (err == ESP_OK && code == 200 && cap.overflowed) err = ESP_ERR_INVALID_SIZE;
        if (err == ESP_OK && code == 200) *captured_size = (size_t)cap.len;
    }

    if (http_code) {
        *http_code = code;
    }

    if (err_out) {
        *err_out = err;
    }

    return err == ESP_OK && code == 200;
}


static bool moonraker_http_get_text(
    const char *host,
    int port,
    const char *api_key,
    const char *path,
    int timeout_ms,
    char *body,
    size_t body_sz,
    int *http_code,
    esp_err_t *err_out)
{
    size_t captured_size = 0;

    if (!moonraker_http_get_raw(
        host,
        port,
        api_key,
        path,
        timeout_ms,
        (uint8_t *)body,
        body_sz,
        &captured_size,
        http_code,
        err_out,
        false)) return false;
    if (!captured_size || memchr(body, 0, captured_size)) {
        if (err_out) *err_out = ESP_ERR_INVALID_RESPONSE;
        return false;
    }
    return true;
}




bool moonraker_test_connection(const char *host,
                                int port,
                                int *http_code,
                                esp_err_t *err_out)
{
    char body[256];

    return moonraker_http_get_raw(
        host,
        port,
        NULL,
        "/server/info",
        1200,
        (uint8_t *)body,
        sizeof(body),
        NULL, /* Status only: the response body is unused. */
        http_code,
        err_out,
        false);
}



bool moonraker_fetch_file_list(const char *host,
                               int port,
                               const char *api_key,
                               char *body,
                               size_t body_sz,
                               int *http_code,
                               esp_err_t *err_out)
{
    return moonraker_http_get_text(
        host,
        port,
        api_key,
        "/server/files/list?root=gcodes",
        2500,
        body,
        body_sz,
        http_code,
        err_out);
}



bool moonraker_fetch_print_stats(const char *host,
                                 int port,
                                 const char *api_key,
                                 char *body,
                                 size_t body_sz,
                                 int *http_code,
                                 esp_err_t *err_out)
{
    return moonraker_http_get_text(
        host,
        port,
        api_key,
        /* A reachable Moonraker server is not enough: webhooks.state
         * tells the inactive chooser whether Klipper is ready to run a
         * printer. This remains one serialized HTTP transaction. */
        "/printer/objects/query?print_stats&webhooks",
        1200,
        body,
        body_sz,
        http_code,
        err_out);
}



static bool moonraker_fetch_thumbnail_encoded_internal(
    const char *host,
    int port,
    const char *api_key,
    const char *encoded_thumb_path,
    uint8_t **out_buf,
    size_t *out_len,
    bool exclusive_owned)
{
    if (!out_buf || !out_len) {
        return false;
    }

    *out_buf = NULL;
    *out_len = 0;
#ifdef PRINTERHMI_DEMO_RUNTIME
    if(demo_mode_enabled()) {
        size_t size=0;const uint8_t *png=demo_files_png(encoded_thumb_path,&size);
        if(!png)return false;
        uint8_t *copy=heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!copy)return false;
        memcpy(copy,png,size);*out_buf=copy;*out_len=size;return true;
    }
#endif

    if (!host ||
        !host[0] ||
        port <= 0 || port > 65535 ||
        !encoded_thumb_path ||
        !encoded_thumb_path[0]) {
        return false;
    }

    char path[896];

    int path_len = snprintf(
        path,
        sizeof(path),
        "/server/files/gcodes/%s",
        encoded_thumb_path);

    if (path_len < 0 ||
        (size_t)path_len >= sizeof(path)) {
        return false;
    }

    const size_t max_len = 512 * 1024;

    uint8_t *buf = heap_caps_malloc(
        max_len,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (!buf) {
        return false;
    }

    size_t captured_size = 0;
    int http_code = 0;
    esp_err_t err = ESP_FAIL;

    bool ok = moonraker_http_get_raw(
        host,
        port,
        api_key,
        path,
        5000,
        buf,
        max_len,
        &captured_size,
        &http_code,
        &err,
        exclusive_owned);

    if (!ok || captured_size < 16 || captured_size > max_len) {
        heap_caps_free(buf);
        return false;
    }

    /* Keep transfer capacity only while receiving. Realloc failure preserves
     * the original allocation, so a valid preview still reaches its owner.
     */
    if (captured_size < max_len) {
        uint8_t *compact = heap_caps_realloc(
            buf, captured_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (compact) buf = compact;
    }

    *out_buf = buf;
    *out_len = captured_size;

    return true;
}


bool moonraker_fetch_thumbnail_encoded(
    const char *host, int port, const char *encoded_thumb_path,
    uint8_t **out_buf, size_t *out_len)
{
    return moonraker_fetch_thumbnail_encoded_internal(
        host, port, NULL, encoded_thumb_path, out_buf, out_len, false);
}

bool moonraker_fetch_thumbnail_encoded_with_api_key(
    const char *host, int port, const char *api_key, const char *encoded_thumb_path,
    uint8_t **out_buf, size_t *out_len)
{
    return moonraker_fetch_thumbnail_encoded_internal(
        host, port, api_key, encoded_thumb_path, out_buf, out_len, false);
}

bool moonraker_fetch_thumbnail_encoded_quiet_with_api_key(
    const char *host, int port, const char *api_key, const char *encoded_thumb_path,
    uint8_t **out_buf, size_t *out_len)
{
    if (!out_buf || !out_len) return false;
    *out_buf = NULL;
    *out_len = 0;
#ifdef PRINTERHMI_DEMO_RUNTIME
    if(demo_mode_enabled())return moonraker_fetch_thumbnail_encoded_internal(host,port,api_key,encoded_thumb_path,out_buf,out_len,false);
#endif
    if (!network_activity_controller_acquire_exclusive(5000)) return false;
    vTaskDelay(pdMS_TO_TICKS(250));
    bool ok = moonraker_fetch_thumbnail_encoded_internal(
        host, port, api_key, encoded_thumb_path, out_buf, out_len, true);
    network_activity_controller_release_exclusive();
    return ok;
}

bool moonraker_fetch_thumbnail_encoded_quiet(
    const char *host, int port, const char *encoded_thumb_path,
    uint8_t **out_buf, size_t *out_len)
{
#ifdef PRINTERHMI_DEMO_RUNTIME
    if(demo_mode_enabled())return moonraker_fetch_thumbnail_encoded_internal(host,port,NULL,encoded_thumb_path,out_buf,out_len,false);
#endif
    return moonraker_fetch_thumbnail_encoded_quiet_with_api_key(
        host, port, NULL, encoded_thumb_path, out_buf, out_len);
}


bool moonraker_fetch_file_metadata(const char *host,
                                   int port,
                                   const char *api_key,
                                   const char *encoded_filename,
                                   char *body,
                                   size_t body_sz,
                                   int *http_code,
                                   esp_err_t *err_out)
{
#ifdef PRINTERHMI_DEMO_RUNTIME
    if(demo_mode_enabled()) {
        bool ok=demo_files_metadata(encoded_filename,body,body_sz);
        if(http_code){*http_code=ok?200:404;}
        if(err_out){*err_out=ok?ESP_OK:ESP_FAIL;}
        return ok;
    }
#endif
    if (http_code) {
        *http_code = 0;
    }

    if (err_out) {
        *err_out = ESP_FAIL;
    }

    if (!encoded_filename || !encoded_filename[0]) {
        if (err_out) {
            *err_out = ESP_ERR_INVALID_ARG;
        }

        return false;
    }

    char path[sizeof(((moonraker_state_t *)0)->printer_file) * 3 + 64];

    int path_len = snprintf(
        path,
        sizeof(path),
        "/server/files/metadata?filename=%s",
        encoded_filename);

    if (path_len < 0 || (size_t)path_len >= sizeof(path)) {
        if (err_out) {
            *err_out = ESP_ERR_INVALID_SIZE;
        }

        return false;
    }

    return moonraker_http_get_text(
        host,
        port,
        api_key,
        path,
        2500,
        body,
        body_sz,
        http_code,
        err_out);
}



bool moonraker_send_gcode_script(const char *host,
                                  int port,
                                  const char *api_key,
                                  const char *cmd,
                                  int *http_code,
                                  esp_err_t *err_out)
{
    if (http_code) {
        *http_code = 0;
    }

    if (err_out) {
        *err_out = ESP_FAIL;
    }

    if (!host || !host[0] || port <= 0 || !cmd || !cmd[0]) {
        return false;
    }

#ifdef PRINTERHMI_DEMO_RUNTIME
    if(demo_mode_enabled()) { bool ok=demo_printer_command(cmd);if(http_code)*http_code=ok?200:400;if(err_out)*err_out=ok?ESP_OK:ESP_ERR_NOT_SUPPORTED;return ok; }
#endif
    const char *admin_method=moonraker_command_admin_method(cmd);
    const char *path=admin_method && strcmp(admin_method,"printer.emergency_stop")==0
        ? "/printer/emergency_stop"
        : admin_method && strcmp(admin_method,"printer.restart")==0
            ? "/printer/restart" : admin_method?"/printer/firmware_restart":"/printer/gcode/script";
    bool emergency=admin_method && strcmp(admin_method,"printer.emergency_stop")==0;
    char url[256];
    const char *ca_pem = NULL;
    int url_len = moonraker_transport_security_build_http_url_for_endpoint(
        host, port, path, url, sizeof(url), &ca_pem)
        ? (int)strlen(url) : -1;

    if (url_len < 0 || (size_t)url_len >= sizeof(url)) {
        return false;
    }

    /*
     * Console commands can contain quotes, backslashes, or line breaks.
     * Build valid JSON in a bounded stack buffer instead of interpolating
     * the command directly into the request body.
     */
    char body[GCODE_COMMAND_JSON_CAPACITY];
    if(admin_method) {
        memcpy(body,"{}",3);
    } else {
    size_t used = 0;
    const char *prefix = "{\"script\":\"";
    const char *suffix = "\"}";
    size_t prefix_length = strlen(prefix);

    if (prefix_length >= sizeof(body)) {
        return false;
    }

    memcpy(body, prefix, prefix_length);
    used = prefix_length;

    for (const unsigned char *cursor =
             (const unsigned char *)cmd;
         *cursor;
         ++cursor) {
        const char *escape = NULL;
        char plain[2] = {(char)*cursor, '\0'};

        switch (*cursor) {
        case '\\':
            escape = "\\\\";
            break;
        case '"':
            escape = "\\\"";
            break;
        case '\n':
            escape = "\\n";
            break;
        case '\r':
            escape = "\\r";
            break;
        case '\t':
            escape = "\\t";
            break;
        default:
            if (*cursor < 0x20) {
                return false;
            }
            escape = plain;
            break;
        }

        size_t escape_length = strlen(escape);
        if (escape_length >= sizeof(body) - used) {
            return false;
        }

        memcpy(body + used, escape, escape_length);
        used += escape_length;
    }

    size_t suffix_length = strlen(suffix);
    if (suffix_length >= sizeof(body) - used) {
        return false;
    }

    memcpy(body + used, suffix, suffix_length);
    used += suffix_length;
    body[used] = '\0';
    }
    int body_len = (int)strlen(body);

    esp_http_client_config_t config = {
        /* API credentials and commands must stay on the selected endpoint. */
        .disable_auto_redirect = true,
        .url = url,
        .cert_pem = ca_pem,
        .method = HTTP_METHOD_POST,
        .timeout_ms = emergency?1500:3000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        return false;
    }

    esp_err_t setup_error = esp_http_client_set_header(
        client, "Content-Type", "application/json");
    if (setup_error == ESP_OK && api_key && api_key[0]) {
        setup_error = esp_http_client_set_header(client, "X-Api-Key", api_key);
    }
    if (setup_error == ESP_OK) {
        setup_error = esp_http_client_set_post_field(client, body, body_len);
    }
    if (setup_error != ESP_OK) {
        esp_http_client_cleanup(client);
        if (err_out) *err_out = setup_error;
        return false;
    }

    bool shared_owner=network_activity_controller_try_begin_shared();
    /* A stop gets a private client even when background HTTP owns the normal
     * request slot. Do not defer the only stop path behind a download/scan. */
    if (!shared_owner && !emergency) {
        esp_http_client_cleanup(client);
        if (err_out) *err_out = ESP_ERR_INVALID_STATE;
        return false;
    }

    esp_err_t err = esp_http_client_perform(client);
    if(shared_owner)network_activity_controller_end_shared();
    int code = esp_http_client_get_status_code(client);

    esp_http_client_cleanup(client);

    if (http_code) {
        *http_code = code;
    }

    if (err_out) {
        *err_out = err;
    }

    return err == ESP_OK && code >= 200 && code < 300;
}

bool moonraker_start_print_file(const char *host,
                                int port,
                                const char *api_key,
                                const char *filename,
                                int *http_code,
                                esp_err_t *err_out, bool *outcome_uncertain,
                                bool (*can_submit)(void *), void *context)
{
    if (outcome_uncertain) *outcome_uncertain = false;
#ifdef PRINTERHMI_DEMO_RUNTIME
    if(demo_mode_enabled()) {
        bool known=demo_files_find(filename)!=NULL;bool ok=known && demo_printer_start_file(filename);
        if(http_code){*http_code=ok?200:known?409:404;}
        if(err_out){*err_out=ok?ESP_OK:ESP_FAIL;}
        return ok;
    }
#endif
    if (http_code) *http_code = 0;
    if (err_out) *err_out = ESP_FAIL;

    if (!host || !host[0] || port <= 0 || port > 65535 || !filename || !filename[0] ||
        strnlen(filename, PRINTER_FILES_MAX_PATH) >= PRINTER_FILES_MAX_PATH) {
        return false;
    }

    char url[160];
    const char *ca_pem = NULL;
    if (!moonraker_transport_security_build_http_url_for_endpoint(
            host, port, "/printer/print/start", url, sizeof(url), &ca_pem)) {
        return false;
    }

    char body[PRINTER_FILES_MAX_PATH * 6 + 32];
    cJSON *request = cJSON_CreateObject();
    if (!request) return false;
    bool encoded = cJSON_AddStringToObject(request, "filename", filename) &&
        cJSON_PrintPreallocated(request, body, sizeof(body), false);
    cJSON_Delete(request);
    if (!encoded) return false;

    esp_http_client_config_t config = {
        /* API credentials and commands must stay on the selected endpoint. */
        .disable_auto_redirect = true,
        .url = url,
        .cert_pem = ca_pem,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 5000,
        .event_handler = moonraker_http_event_handler,
        .user_data = NULL,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        if (err_out) *err_out = ESP_FAIL;
        return false;
    }

    esp_err_t setup_error = esp_http_client_set_header(
        client, "Content-Type", "application/json");
    if (setup_error == ESP_OK && api_key && api_key[0]) {
        setup_error = esp_http_client_set_header(client, "X-Api-Key", api_key);
    }
    if (setup_error == ESP_OK) {
        setup_error = esp_http_client_set_post_field(client, body, strlen(body));
    }
    if (setup_error != ESP_OK) {
        esp_http_client_cleanup(client);
        if (err_out) *err_out = setup_error;
        return false;
    }

    if (!network_activity_controller_try_begin_shared()) {
        esp_http_client_cleanup(client);
        if (err_out) *err_out = ESP_ERR_INVALID_STATE;
        return false;
    }

    /* A queued request may outlive the printer/job that was reviewed. Check
     * after building the client and taking the network slot, before the POST. */
    if (can_submit && !can_submit(context)) {
        network_activity_controller_end_shared();
        esp_http_client_cleanup(client);
        if (err_out) *err_out = ESP_ERR_INVALID_STATE;
        return false;
    }

    esp_err_t err = esp_http_client_perform(client);
    network_activity_controller_end_shared();
    int code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    /* A transport error after submission cannot prove that Moonraker
     * did not receive and act on the POST. Never retry it automatically. */
    if (outcome_uncertain) *outcome_uncertain = err != ESP_OK || code < 100 || code >= 500;
    if (http_code) *http_code = code;
    if (err_out) *err_out = err;

    return err == ESP_OK && code >= 200 && code < 300;
}
