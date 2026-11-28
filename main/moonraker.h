#pragma once

#include "print_estimates.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_http_client.h"

/*
 * Moonraker module.
 * Owns shared transport helpers now.
 * State object is the bridge toward removing globals from main.c.
 */

#define MOONRAKER_MAX_HOTENDS 4
#define MOONRAKER_HOTEND_NAME_MAX 24

#define MOONRAKER_MAX_FILAMENT_SENSORS 4
#define MOONRAKER_FILAMENT_SENSOR_NAME_MAX 64

typedef struct {
    char object_name[MOONRAKER_HOTEND_NAME_MAX];
    double temperature;
    double target;
    bool active;
} moonraker_hotend_t;

typedef struct {
    char object_name[MOONRAKER_FILAMENT_SENSOR_NAME_MAX];
    bool enabled;
    bool status_known;
    bool filament_detected;
} moonraker_filament_sensor_t;

typedef struct {
    bool discovered;
    bool truncated;
    size_t total_count;
    size_t sensor_count;
    moonraker_filament_sensor_t
        sensors[MOONRAKER_MAX_FILAMENT_SENSORS];
} moonraker_filament_state_t;

typedef enum {
    MOONRAKER_FILAMENT_UNKNOWN = 0,
    MOONRAKER_FILAMENT_ABSENT,
    MOONRAKER_FILAMENT_CHECKING,
    MOONRAKER_FILAMENT_READY,
    MOONRAKER_FILAMENT_RUNOUT,
    MOONRAKER_FILAMENT_DISABLED
} moonraker_filament_status_t;

typedef struct {
    bool discovered;

    bool has_heated_bed;
    bool has_part_fan;
    bool has_exclude_object;
    bool has_bed_mesh;

    bool has_drybox_center_sensor;
    bool has_drybox_environment_sensor;
    bool has_drybox_heater;
    bool has_drybox_fan;
    bool has_drybox_macros;

    size_t filament_sensor_count;
} moonraker_capabilities_t;

typedef struct {
    double chamber_temp;
    double air_temp;
    double humidity;

    int drybox_selected_program;
    int drybox_active_program;

    double heater_target;
    bool heater_on;
    double drybox_fan_speed;

    double part_fan_speed;
    double speed_factor;
    double flow_factor;

    double live_velocity;
    double live_flow;

    /*
     * Live Toolhead state. Position is the reported physical Toolhead
     * position. z_offset is the current runtime G-code Z offset derived from
     * gcode_move.homing_origin[2].
     */
    bool toolhead_position_valid;
    double toolhead_x;
    double toolhead_y;
    double toolhead_z;
    char homed_axes[8];
    double z_offset;

    /*
     * Compatibility values used by the existing single-hotend UI. They
     * mirror the active hotend when capability-aware data is available.
     */
    double nozzle_temp;
    double nozzle_target;

    size_t hotend_count;
    char active_hotend[MOONRAKER_HOTEND_NAME_MAX];
    moonraker_hotend_t hotends[MOONRAKER_MAX_HOTENDS];

    moonraker_capabilities_t capabilities;

    double bed_temp;
    double bed_target;

    double progress;
    print_estimate_sample_t estimate_sample;
    double print_duration;
    double current_gcode_z;

    int current_layer;
    int total_layer;

    bool live_data_ok;
    bool moonraker_ok;

    uint32_t print_job_revision; /* Changes when the observed job context is invalidated. */
    char printer_state[32];
    char printer_file[256];
} moonraker_state_t;

/*
 * One complete sample produced by the legacy HTTP polling fallback.
 * Keeping this transport payload separate from moonraker_state_t prevents
 * the fallback from overwriting capability, toolhead, and WebSocket-owned
 * fields when it publishes a sample.
 */
typedef struct {
    double chamber_temp;
    double air_temp;
    double humidity;
    double heater_target;
    bool heater_on;
    double drybox_fan_speed;
    double part_fan_speed;
    double speed_factor;
    double flow_factor;
    double live_velocity;
    double live_flow;
    double nozzle_temp;
    double nozzle_target;
    double bed_temp;
    double bed_target;
    double progress;
    print_estimate_sample_t estimate_sample;
    double print_duration;
    double current_gcode_z;
    bool progress_from_virtual_sdcard;
    int current_layer;
    int total_layer;
    bool live_data_ok;
    bool moonraker_ok;
    const char *printer_state;
    const char *printer_file;
    const moonraker_hotend_t *hotends;
    size_t hotend_count;
} moonraker_http_fallback_update_t;

#define MOONRAKER_EXCLUDE_MAX_OBJECTS 48
#define MOONRAKER_EXCLUDE_NAME_MAX 96
#define MOONRAKER_EXCLUDE_MAX_POLYGON_POINTS 64

typedef struct {
    double x;
    double y;
} moonraker_exclude_point_t;

typedef struct {
    char name[MOONRAKER_EXCLUDE_NAME_MAX];
    bool excluded;
    bool current;
    bool has_center;
    uint16_t polygon_count;
    moonraker_exclude_point_t center;
    moonraker_exclude_point_t
        polygon[MOONRAKER_EXCLUDE_MAX_POLYGON_POINTS];
} moonraker_exclude_object_t;

typedef struct {
    bool available;
    bool truncated;
    bool bed_bounds_valid;
    size_t object_count;
    double bed_min_x;
    double bed_min_y;
    double bed_max_x;
    double bed_max_y;
    char current_object[MOONRAKER_EXCLUDE_NAME_MAX];
    moonraker_exclude_object_t objects[MOONRAKER_EXCLUDE_MAX_OBJECTS];
} moonraker_exclude_state_t;

typedef struct {
    char *buf;
    int len;
    int cap;
    bool overflowed;
} http_capture_t;

void moonraker_module_init(void);

void moonraker_state_snapshot(moonraker_state_t *out);
#ifdef PRINTERHMI_DEMO_RUNTIME
void moonraker_state_publish_demo(const moonraker_state_t *,const moonraker_filament_state_t *,const bool excluded[2]);
#endif
/* Expire stale WebSocket state atomically against status publication. */
void moonraker_state_expire_websocket(int64_t maximum_age_us, bool transport_connected);
void moonraker_filament_state_snapshot(
    moonraker_filament_state_t *out);
void moonraker_exclude_state_snapshot(moonraker_exclude_state_t *out);
bool moonraker_exclude_objects_available(void);
void moonraker_state_reset(void);

void moonraker_state_set_drybox_programs(
    int selected_program,
    int active_program);

void moonraker_state_set_connection(
    bool live_data_ok,
    bool moonraker_ok);

void moonraker_state_configure_hotends(
    const char names[][MOONRAKER_HOTEND_NAME_MAX],
    size_t count);

void moonraker_filament_state_configure(
    const char names[][MOONRAKER_FILAMENT_SENSOR_NAME_MAX],
    size_t count,
    size_t total_count);

moonraker_filament_status_t moonraker_filament_state_status(
    const moonraker_filament_state_t *state,
    size_t *present_out,
    size_t *enabled_out);

void moonraker_state_configure_capabilities(
    const moonraker_capabilities_t *capabilities);

typedef enum {
    MOONRAKER_WEBSOCKET_MESSAGE_IGNORED = 0,
    MOONRAKER_WEBSOCKET_MESSAGE_STATUS,
    MOONRAKER_WEBSOCKET_MESSAGE_FILELIST_CHANGED,
    MOONRAKER_WEBSOCKET_MESSAGE_KLIPPY_READY,
    MOONRAKER_WEBSOCKET_MESSAGE_KLIPPY_SHUTDOWN,
    MOONRAKER_WEBSOCKET_MESSAGE_KLIPPY_DISCONNECTED
} moonraker_websocket_message_t;

/*
 * Merge or classify one complete Moonraker WebSocket JSON-RPC message.
 * Status messages update the synchronized live-state snapshot. File-list
 * and Klippy lifecycle notifications are returned to the transport owner.
 */
moonraker_websocket_message_t moonraker_state_merge_websocket_json(
    const char *json,
    size_t length);

void moonraker_state_publish_http_fallback(
    const moonraker_http_fallback_update_t *update);

esp_err_t moonraker_http_event_handler(esp_http_client_event_t *evt);

bool moonraker_find_thumbnail_path(const char *json, const char *file, char *out, size_t out_sz);

bool moonraker_test_connection(const char *host,
                                int port,
                                int *http_code,
                                esp_err_t *err_out);

bool moonraker_fetch_file_list(const char *host,
                               int port,
                               const char *api_key,
                               char *body,
                               size_t body_sz,
                               int *http_code,
                               esp_err_t *err_out);


bool moonraker_fetch_print_stats(const char *host,
                                 int port,
                                 const char *api_key,
                                 char *body,
                                 size_t body_sz,
                                 int *http_code,
                                 esp_err_t *err_out);

bool moonraker_fetch_file_metadata(const char *host,
                                   int port,
                                   const char *api_key,
                                   const char *encoded_filename,
                                   char *body,
                                   size_t body_sz,
                                   int *http_code,
                                   esp_err_t *err_out);

bool moonraker_send_gcode_script(const char *host,
                                  int port,
                                  const char *api_key,
                                  const char *cmd,
                                  int *http_code,
                                  esp_err_t *err_out);

/* The optional guard runs after client setup, immediately before the live POST. */
bool moonraker_start_print_file(const char *host,
                                int port,
                                const char *api_key,
                                const char *filename,
                                int *http_code,
                                esp_err_t *err_out, bool *outcome_uncertain,
                                bool (*can_submit)(void *), void *context);


bool moonraker_fetch_thumbnail_encoded(const char *host,
                                       int port,
                                       const char *encoded_thumb_path,
                                       uint8_t **out_buf,
                                       size_t *out_len);

/* Pass the request owner's captured key; never infer credentials from the active printer. */
bool moonraker_fetch_thumbnail_encoded_with_api_key(
    const char *host, int port, const char *api_key, const char *encoded_thumb_path,
    uint8_t **out_buf, size_t *out_len);
bool moonraker_fetch_thumbnail_encoded_quiet_with_api_key(
    const char *host, int port, const char *api_key, const char *encoded_thumb_path,
    uint8_t **out_buf, size_t *out_len);

bool moonraker_fetch_thumbnail_encoded_quiet(
    const char *host,
    int port,
    const char *encoded_thumb_path,
    uint8_t **out_buf,
    size_t *out_len);
