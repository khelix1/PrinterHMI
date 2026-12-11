#include "macro_controller.h"
#include "drybox_commands.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"

static const char TAG[] = "macro_controller";
static const char MACRO_PREFIX[] = "gcode_macro ";
#define MACRO_FAVORITES_MAX 8
#define MACRO_NVS_NAMESPACE "netcfg"
#define MACRO_FAVORITES_KEY "mac_favs"

typedef struct {
    char names[MACRO_FAVORITES_MAX][MACRO_CONTROLLER_NAME_MAX];
} macro_favorites_t;
static macro_favorites_t s_favorites;
static bool s_favorites_loaded = false;

typedef struct {
    macro_parameter_catalog_t parameters[MACRO_CONTROLLER_MAX_MACROS];
    macro_controller_status_t status;
    char names[MACRO_CONTROLLER_MAX_MACROS]
              [MACRO_CONTROLLER_NAME_MAX];
} macro_store_t;

static macro_store_t *s_store = NULL;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;


static int compare_macro_names(
    const void *left,
    const void *right)
{
    return strcmp(
        (const char *)left,
        (const char *)right);
}


static bool load_favorites(void)
{
    if (s_favorites_loaded) return true;
    macro_favorites_t loaded = {0};
    nvs_handle_t handle;
    esp_err_t error = nvs_open(MACRO_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (error != ESP_OK && error != ESP_ERR_NVS_NOT_FOUND) return false;
    if (error == ESP_OK) {
        size_t size = sizeof(loaded);
        error = nvs_get_blob(handle, MACRO_FAVORITES_KEY, &loaded, &size);
        nvs_close(handle);
        if (error != ESP_OK && error != ESP_ERR_NVS_NOT_FOUND) return false;
        if (error == ESP_OK && size != sizeof(loaded)) return false;
        if (error == ESP_ERR_NVS_NOT_FOUND) memset(&loaded, 0, sizeof(loaded));
    }
    for (size_t i = 0; i < MACRO_FAVORITES_MAX; ++i) {
        /* A corrupt NVS blob must never reach strcmp without a terminator. */
        if (!memchr(loaded.names[i], '\0', sizeof(loaded.names[i]))) {
            memset(loaded.names[i], 0, sizeof(loaded.names[i]));
        }
    }
    s_favorites = loaded;
    s_favorites_loaded = true;
    return true;
}

static bool save_favorites(const macro_favorites_t *favorites)
{
    nvs_handle_t handle;
    if (nvs_open(MACRO_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t error = nvs_set_blob(handle, MACRO_FAVORITES_KEY, favorites, sizeof(*favorites));
    if (error == ESP_OK) error = nvs_commit(handle);
    nvs_close(handle);
    return error == ESP_OK;
}

bool macro_controller_is_favorite(const char *name)
{
    if (!name || !name[0] || !load_favorites()) return false;
    for (size_t i = 0; i < MACRO_FAVORITES_MAX; ++i) {
        if (strcmp(s_favorites.names[i], name) == 0) return true;
    }
    return false;
}

bool macro_controller_set_favorite(const char *name, bool favorite)
{
    if (!name || !name[0] || strnlen(name, MACRO_CONTROLLER_NAME_MAX) >=
        MACRO_CONTROLLER_NAME_MAX || !load_favorites()) return false;
    macro_favorites_t updated = s_favorites;
    size_t found = MACRO_FAVORITES_MAX, empty = MACRO_FAVORITES_MAX;
    for (size_t i = 0; i < MACRO_FAVORITES_MAX; ++i) {
        if (!strcmp(updated.names[i], name)) found = i;
        if (!updated.names[i][0] && empty == MACRO_FAVORITES_MAX) empty = i;
    }
    if (favorite == (found != MACRO_FAVORITES_MAX)) return true;
    if (favorite) {
        if (empty == MACRO_FAVORITES_MAX) return false;
        snprintf(updated.names[empty], sizeof(updated.names[empty]), "%s", name);
    } else {
        for (size_t i = 0; i < MACRO_FAVORITES_MAX; ++i) {
            if (!strcmp(updated.names[i], name)) {
                memset(updated.names[i], 0, sizeof(updated.names[i]));
            }
        }
    }
    if (!save_favorites(&updated)) return false;
    s_favorites = updated;
    return true;
}

bool macro_controller_init(void)
{
    if (s_store) {
        return true;
    }

    s_store = heap_caps_calloc(
        1,
        sizeof(*s_store),
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (s_store) {
        ESP_LOGI(
            TAG,
            "Macro catalog allocated permanently in PSRAM: %u bytes",
            (unsigned)sizeof(*s_store));
        return true;
    }

    s_store = heap_caps_calloc(
        1,
        sizeof(*s_store),
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

    if (!s_store) {
        ESP_LOGE(TAG, "Unable to allocate macro catalog");
        return false;
    }

    ESP_LOGW(TAG, "Macro catalog using internal RAM fallback");
    return true;
}


void macro_controller_update_from_objects(
    const struct cJSON *objects)
{
    if (!s_store) {
        return;
    }

    portENTER_CRITICAL(&s_lock);

    memset(s_store->parameters, 0, sizeof(s_store->parameters));
    memset(
        s_store->names,
        0,
        sizeof(s_store->names));

    s_store->status.discovered =
        cJSON_IsArray(objects);
    s_store->status.count = 0;
    s_store->status.drybox_command_mask = 0;
    s_store->status.total_count = 0;
    s_store->status.truncated = false;

    if (cJSON_IsArray(objects)) {
        size_t prefix_length =
            strlen(MACRO_PREFIX);
        const cJSON *entry = NULL;

        cJSON_ArrayForEach(entry, objects) {
            if (!cJSON_IsString(entry) ||
                !entry->valuestring ||
                strncmp(
                    entry->valuestring,
                    MACRO_PREFIX,
                    prefix_length) != 0) {
                continue;
            }

            const char *name =
                entry->valuestring + prefix_length;

            /*
             * Klipper convention uses a leading underscore for internal
             * helper macros. The operator page shows only public actions.
             */
            if (!name[0] || name[0] == '_') {
                continue;
            }

            ++s_store->status.total_count;
            for (unsigned i = 0; i < DRYBOX_COMMAND_COUNT; ++i) {
                if (!strcmp(name, drybox_commands[i])) s_store->status.drybox_command_mask |= 1U << i;
            }

            if (strnlen(name, MACRO_CONTROLLER_NAME_MAX) >= MACRO_CONTROLLER_NAME_MAX ||
                s_store->status.count >= MACRO_CONTROLLER_MAX_MACROS) {
                s_store->status.truncated = true;
                continue;
            }

            snprintf(
                s_store->names[s_store->status.count],
                MACRO_CONTROLLER_NAME_MAX,
                "%.*s",
                MACRO_CONTROLLER_NAME_MAX - 1,
                name);
            ++s_store->status.count;
        }

        qsort(
            s_store->names,
            s_store->status.count,
            sizeof(s_store->names[0]),
            compare_macro_names);
    }

    ++s_store->status.generation;
    if (s_store->status.generation == 0) {
        s_store->status.generation = 1;
    }

    portEXIT_CRITICAL(&s_lock);
}


void macro_controller_status(
    macro_controller_status_t *out)
{
    if (!out) {
        return;
    }

    memset(out, 0, sizeof(*out));
    if (!s_store) {
        return;
    }

    portENTER_CRITICAL(&s_lock);
    *out = s_store->status;
    portEXIT_CRITICAL(&s_lock);
}


bool macro_controller_get(
    size_t index,
    char *output,
    size_t output_size)
{
    if (!s_store || !output || output_size == 0) {
        return false;
    }

    bool found = false;
    portENTER_CRITICAL(&s_lock);

    if (index < s_store->status.count) {
        snprintf(
            output,
            output_size,
            "%s",
            s_store->names[index]);
        found = true;
    }

    portEXIT_CRITICAL(&s_lock);
    return found;
}

bool macro_controller_contains(const char *name)
{
    if (!s_store || !name || !name[0]) return false;
    bool found = false;
    portENTER_CRITICAL(&s_lock);
    for (size_t i = 0; s_store->status.discovered && i < s_store->status.count; ++i) {
        if (!strcmp(name, s_store->names[i])) { found = true; break; }
    }
    portEXIT_CRITICAL(&s_lock);
    return found;
}

void macro_controller_update_parameters(const struct cJSON *config)
{
    if (!s_store) return;
    /* Parse outside the lock; copy one bounded entry after checking catalog revision. */
    macro_controller_status_t status;
    macro_controller_status(&status);
    for (size_t i = 0; i < status.count; ++i) {
        char name[MACRO_CONTROLLER_NAME_MAX], section[MACRO_CONTROLLER_NAME_MAX + 16];
        if (!macro_controller_get(i, name, sizeof(name))) continue;
        snprintf(section, sizeof(section), "gcode_macro %s", name);
        const cJSON *definition = cJSON_GetObjectItem(config, section);
        const cJSON *gcode = cJSON_GetObjectItemCaseSensitive(definition, "gcode");
        macro_parameter_catalog_t parameters;
        macro_parameter_detect(cJSON_IsString(gcode) ? gcode->valuestring : NULL, &parameters);
        portENTER_CRITICAL(&s_lock);
        if (s_store->status.generation != status.generation) {
            portEXIT_CRITICAL(&s_lock);
            return;
        }
        s_store->parameters[i] = parameters;
        portEXIT_CRITICAL(&s_lock);
    }
    portENTER_CRITICAL(&s_lock);
    if (s_store->status.generation == status.generation) {
        if (++s_store->status.generation == 0) s_store->status.generation = 1;
    }
    portEXIT_CRITICAL(&s_lock);
}

bool macro_controller_parameters(const char *name, macro_parameter_catalog_t *out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!s_store || !name) return false;
    bool found = false;
    portENTER_CRITICAL(&s_lock);
    for (size_t i = 0; i < s_store->status.count; ++i) {
        if (!strcmp(name, s_store->names[i])) {
            *out = s_store->parameters[i];
            found = true;
            break;
        }
    }
    portEXIT_CRITICAL(&s_lock);
    return found;
}
