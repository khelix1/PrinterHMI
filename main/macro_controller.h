#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "macro_parameter_utils.h"

#define MACRO_CONTROLLER_MAX_MACROS 64
#define MACRO_CONTROLLER_NAME_MAX 64

struct cJSON;

typedef struct {
    bool discovered;
    bool truncated;
    size_t count;
    size_t total_count;
    uint32_t generation;
    unsigned drybox_command_mask; /* Includes commands beyond the browsable limit. */
} macro_controller_status_t;

/*
 * Allocates one bounded permanent macro catalog in PSRAM, with internal RAM
 * as a fallback. The allocation is retained for the application lifetime.
 */
bool macro_controller_init(void);

/* Refresh the catalog from Moonraker's printer.objects.list result array. */
void macro_controller_update_from_objects(
    const struct cJSON *objects);

void macro_controller_status(
    macro_controller_status_t *out);

bool macro_controller_get(
    size_t index,
    char *output,
    size_t output_size);

/* Check a full name against the currently discovered catalog under its lock. */
bool macro_controller_contains(const char *name);

/* Favorites are panel-local shortcuts; the macro itself remains in Klipper. */
bool macro_controller_is_favorite(const char *name);
/* Returns storage success; on failure the in-memory favorites stay unchanged. */
bool macro_controller_set_favorite(const char *name, bool favorite);

/* Config is the configfile.config map returned by Moonraker. */
void macro_controller_update_parameters(const struct cJSON *config);
bool macro_controller_parameters(const char *name, macro_parameter_catalog_t *out);
