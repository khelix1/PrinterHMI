#include "printer_profile_health.h"

#include <stdint.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "printer_preview_identity.h"

#include "moonraker_config_controller.h"

static const char *TAG = "printer_health";

static bool
    s_known[MOONRAKER_CONFIG_MAX_PROFILES];

static bool
    s_online[MOONRAKER_CONFIG_MAX_PROFILES];

/*
 * A busy Moonraker can miss one background probe while its live connection
 * remains healthy. Require two consecutive failures before taking a printer
 * that was known online offline. First discovery and recovery stay immediate.
 */
#define PROFILE_HEALTH_FAILURE_THRESHOLD 2

static uint8_t
    s_failures[MOONRAKER_CONFIG_MAX_PROFILES];

/* Per-profile endpoint fingerprints are runtime-only and contain no
 * credentials.  They prevent an active-profile selection from clearing
 * valid health for every unchanged card. */
static uint32_t s_endpoint_revision[MOONRAKER_CONFIG_MAX_PROFILES];
static bool s_endpoint_configured[MOONRAKER_CONFIG_MAX_PROFILES];
static char s_endpoint_host[MOONRAKER_CONFIG_MAX_PROFILES]
                           [MOONRAKER_CONFIG_HOST_LENGTH];
static int s_endpoint_port[MOONRAKER_CONFIG_MAX_PROFILES];
static char s_printer_state[MOONRAKER_CONFIG_MAX_PROFILES]
                           [PRINTER_PROFILE_HEALTH_STATE_LENGTH];
/* Successful authoritative live snapshots only. A failed request must never
 * refresh this timestamp or prolong a stale ONLINE presentation. */
static int64_t s_last_live_success_us[MOONRAKER_CONFIG_MAX_PROFILES];

static char s_job_file[MOONRAKER_CONFIG_MAX_PROFILES][PRINTER_PROFILE_HEALTH_FILE_LENGTH];
static portMUX_TYPE s_health_lock = portMUX_INITIALIZER_UNLOCKED;
static int s_next_profile = 0; /* Only the inactive worker advances the cursor. */

static void copy_job_file(int index, const char *file)
{
    s_job_file[index][0] = '\0';
    if (printer_preview_has_name(file) && strlen(file) < sizeof(s_job_file[index]))
        strlcpy(s_job_file[index], file, sizeof(s_job_file[index]));
}


static bool endpoint_matches(
    int index,
    const moonraker_profile_t *profile)
{
    return index >= 0 &&
        index < MOONRAKER_CONFIG_MAX_PROFILES &&
        profile &&
        profile->configured &&
        s_endpoint_configured[index] &&
        s_endpoint_revision[index] == moonraker_config_connection_revision(index) &&
        s_endpoint_port[index] == profile->port &&
        strcmp(s_endpoint_host[index], profile->host) == 0;
}

static void remember_endpoint(
    int index,
    const moonraker_profile_t *profile)
{
    bool configured = profile && profile->configured;

    s_endpoint_revision[index] = moonraker_config_connection_revision(index);
    s_endpoint_configured[index] = configured;
    s_endpoint_port[index] = configured ? profile->port : 0;
    strlcpy(
        s_endpoint_host[index],
        configured ? profile->host : "",
        sizeof(s_endpoint_host[index]));
}

void printer_profile_health_reconcile(void)
{
    for (int index = 0;
         index < MOONRAKER_CONFIG_MAX_PROFILES;
         ++index) {
        const moonraker_profile_t *profile =
            moonraker_config_profile(index);

        portENTER_CRITICAL(&s_health_lock);
        if (!endpoint_matches(index, profile)) {
            s_known[index] = false;
            s_online[index] = false;
            s_failures[index] = 0;
            s_printer_state[index][0] = '\0';
            s_job_file[index][0] = '\0';
            s_last_live_success_us[index] = 0;
        }

        remember_endpoint(index, profile);
        portEXIT_CRITICAL(&s_health_lock);
    }

}

bool printer_profile_health_get(
    int profile_index,
    bool *known_out)
{
    printer_profile_health_view_t view;
    printer_profile_health_view(profile_index, 0, &view);
    if (known_out) *known_out = view.known;
    return view.online;
}

void printer_profile_health_view(int index, int64_t maximum_age_us,
    printer_profile_health_view_t *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (index < 0 || index >= MOONRAKER_CONFIG_MAX_PROFILES) return;
    const moonraker_profile_t *profile = moonraker_config_profile(index);
    portENTER_CRITICAL(&s_health_lock);
    if (endpoint_matches(index, profile)) {
        out->known = s_known[index];
        out->online = s_online[index];
        int64_t updated = s_last_live_success_us[index];
        out->fresh = updated > 0 && maximum_age_us >= 0 &&
            esp_timer_get_time() - updated <= maximum_age_us;
        memcpy(out->state, s_printer_state[index], sizeof(out->state));
        memcpy(out->file, s_job_file[index], sizeof(out->file));
    }
    portEXIT_CRITICAL(&s_health_lock);
}

void printer_profile_health_set_live_state(
    int profile_index,
    bool known,
    bool online,
    const char *printer_state, const char *file)
{
    if (profile_index < 0 ||
        profile_index >= MOONRAKER_CONFIG_MAX_PROFILES) {
        return;
    }

    const moonraker_profile_t *profile = moonraker_config_profile(profile_index);
    portENTER_CRITICAL(&s_health_lock);
    remember_endpoint(profile_index, profile);
    online = known && online;
    bool changed =
        s_known[profile_index] != known ||
        (known && s_online[profile_index] != online);

    s_known[profile_index] = known;
    s_online[profile_index] = online;
    s_failures[profile_index] = 0;
    strlcpy(
        s_printer_state[profile_index],
        printer_state ? printer_state : "",
        sizeof(s_printer_state[profile_index]));

    copy_job_file(profile_index, online ? file : NULL);
    s_last_live_success_us[profile_index] = online ? esp_timer_get_time() : 0;
    portEXIT_CRITICAL(&s_health_lock);

    if (changed && known) {
        ESP_LOGI(
            TAG,
            "Profile %d is %s",
            profile_index + 1,
            online ? "online" : "offline");
    }
}

void printer_profile_health_set(
    int profile_index,
    bool known,
    bool online)
{
    printer_profile_health_set_live_state(
        profile_index, known, online, NULL, NULL);
}

bool printer_profile_health_get_live_state(
    int profile_index,
    char *out,
    size_t out_size)
{
    if (!out || !out_size) return false;
    printer_profile_health_view_t view;
    printer_profile_health_view(profile_index, 0, &view);
    strlcpy(out, view.state, out_size);
    return out[0] != '\0';
}

bool printer_profile_health_live_state_fresh(int index, int64_t maximum_age_us)
{
    printer_profile_health_view_t view;
    printer_profile_health_view(index, maximum_age_us, &view);
    return view.fresh;
}

/* The preview worker reports transport results through this hysteretic
 * path. A transient Hosted/LAN collision is not evidence that another
 * printer is offline. */
bool printer_profile_health_report_live_state(int index,
    uint32_t connection_revision, bool online, const char *state, const char *file)
{
    if (index < 0 || index >= MOONRAKER_CONFIG_MAX_PROFILES) return false;

    const moonraker_profile_t *profile = moonraker_config_profile(index);
    bool changed = false, job_changed = false;
    unsigned misses = 0;

    portENTER_CRITICAL(&s_health_lock);
    if (!endpoint_matches(index, profile) || s_endpoint_revision[index] != connection_revision) {
        portEXIT_CRITICAL(&s_health_lock);
        return false;
    }
    if (online) {
        changed = !s_known[index] || !s_online[index];
        bool had_file = s_job_file[index][0] != '\0';
        bool has_file = printer_preview_has_name(file) && strlen(file) < sizeof(s_job_file[index]);
        job_changed = had_file != has_file ||
            (had_file && has_file && !printer_preview_same_file(s_job_file[index], file));
        s_known[index] = s_online[index] = true;
        s_failures[index] = 0;
        strlcpy(s_printer_state[index], state ? state : "", sizeof(s_printer_state[index]));
        copy_job_file(index, file);
        s_last_live_success_us[index] = esp_timer_get_time();
    } else if (!s_known[index] || (s_online[index] && ++s_failures[index] >= PROFILE_HEALTH_FAILURE_THRESHOLD)) {
        changed = true;
        s_known[index] = true;
        s_online[index] = false;
        s_failures[index] = PROFILE_HEALTH_FAILURE_THRESHOLD;
        s_printer_state[index][0] = '\0';
        s_job_file[index][0] = '\0';
        s_last_live_success_us[index] = 0;
    } else if (s_online[index]) {
        misses = s_failures[index];
    }
    portEXIT_CRITICAL(&s_health_lock);

    if (changed)
        ESP_LOGI(TAG, "Profile %d is %s", index + 1, online ? "online" : "offline");
    if (misses)
        ESP_LOGW(TAG, "Profile %d preview probe missed (%u/%u)", index + 1, misses,
            (unsigned)PROFILE_HEALTH_FAILURE_THRESHOLD);
    return job_changed;
}


/* Klipper can briefly report startup after its Moonraker endpoint is
 * reachable. This is neither a live printer nor a confirmed fault. */
void printer_profile_health_set_verifying(int profile_index)
{
    printer_profile_health_set_live_state(profile_index, false, false, "startup", NULL);
}

int printer_profile_health_take_next_index(void)
{
    /* Inactive edits deliberately leave the active transport generation alone. */
    printer_profile_health_reconcile();

    /* Empty slots do not consume a polling turn. This makes the actual
     * configured profile set refresh as often as the one-second worker
     * permits, with no new concurrent network work. */
    for (int attempt = 0;
         attempt < MOONRAKER_CONFIG_MAX_PROFILES;
         ++attempt) {
        int index = s_next_profile;
        s_next_profile =
            (s_next_profile + 1) % MOONRAKER_CONFIG_MAX_PROFILES;

        const moonraker_profile_t *profile =
            moonraker_config_profile(index);
        if (profile && profile->configured) {
            return index;
        }
    }

    return -1;
}
