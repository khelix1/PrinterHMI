#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Lightweight multi-printer health cache.
 *
 * The existing combined status/preview worker reports health results here.
 * This cache starts no task, timer or separate endpoint probe.
 */
/* Preserve unchanged endpoints; clear health only where config changed. */
void printer_profile_health_reconcile(void);

bool printer_profile_health_get(
    int profile_index,
    bool *known_out);


#define PRINTER_PROFILE_HEALTH_STATE_LENGTH 32

#define PRINTER_PROFILE_HEALTH_FILE_LENGTH 160
typedef struct {
    bool known, online, fresh;
    char state[PRINTER_PROFILE_HEALTH_STATE_LENGTH];
    char file[PRINTER_PROFILE_HEALTH_FILE_LENGTH];
} printer_profile_health_view_t;

/* State, job and freshness belong to the same observation. */
void printer_profile_health_view(int profile_index, int64_t maximum_age_us,
    printer_profile_health_view_t *out);

/* Updated by the combined inactive-printer status/preview worker. */
void printer_profile_health_set(
    int profile_index,
    bool known,
    bool online);

/* Last observed job state, or a Klipper startup/fault state when unavailable. */
void printer_profile_health_set_live_state(
    int profile_index,
    bool known,
    bool online,
    const char *printer_state, const char *file);

bool printer_profile_health_get_live_state(
    int profile_index,
    char *out,
    size_t out_size);

bool printer_profile_health_live_state_fresh(
    int profile_index,
    int64_t maximum_age_us);

/* Reports one serialized inactive-worker result. Failed requests require
 * confirmation before changing an already-online profile to OFFLINE. */
/* Returns true when an accepted online observation changes the job path. */
bool printer_profile_health_report_live_state(int profile_index,
    uint32_t connection_revision, bool online, const char *printer_state,
    const char *file);

/* Indicates a reachable Moonraker endpoint while Klipper is starting. */
void printer_profile_health_set_verifying(int profile_index);


/* Shared round-robin cursor for the existing runtime worker. */
int printer_profile_health_take_next_index(void);
