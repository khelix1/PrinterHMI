#include "moonraker_config_controller.h"
#include "camera_catalog_storage.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "nvs.h"

#define DEFAULT_MOONRAKER_HOST "moonraker.local"
#define DEFAULT_MOONRAKER_PORT 7125

#define MOONRAKER_NVS_NAMESPACE "netcfg"
#define MOONRAKER_SCHEMA_KEY    "mp_schema"
#define MOONRAKER_ACTIVE_KEY    "mp_active"
#define MOONRAKER_SCHEMA_VALUE  1

static const char *TAG = "moonraker_config";

static moonraker_profile_t
    s_profiles[MOONRAKER_CONFIG_MAX_PROFILES];

static uint32_t s_connection_revision[MOONRAKER_CONFIG_MAX_PROFILES];

/* Non-secret lifetime of a slot's saved previews; zero is the legacy
 * lifetime. UINT32_MAX disables disk previews if the key is unreadable. */
static uint32_t s_preview_scope[MOONRAKER_CONFIG_MAX_PROFILES];

static void advance_connection_revision(int index)
{
    __atomic_add_fetch(&s_connection_revision[index], 1u, __ATOMIC_RELEASE);
}

static bool same_connection(const moonraker_profile_t *a, const moonraker_profile_t *b)
{
    return a->configured == b->configured && a->port == b->port &&
        a->secure_transport == b->secure_transport &&
        !strcmp(a->host, b->host) && !strcmp(a->api_key, b->api_key);
}

static int s_active_profile = 0;
/* An incomplete read must never be written back as an empty/default profile.
 * A successful reload or explicit complete backup replacement clears this. */
static bool s_storage_readable = true;

/*
 * A 32-bit read/write is atomic on the ESP32-P4. Volatile ensures the
 * polling task observes profile changes made by the LVGL task.
 */
static volatile uint32_t s_configuration_generation = 1;


static void advance_configuration_generation(void)
{
    ++s_configuration_generation;

    if (s_configuration_generation == 0) {
        s_configuration_generation = 1;
    }
}


static void copy_text(
    char *destination,
    size_t destination_size,
    const char *source)
{
    if (!destination || destination_size == 0) {
        return;
    }

    if (!source) {
        source = "";
    }

    strlcpy(
        destination,
        source,
        destination_size);
}


static bool valid_port(int port)
{
    return port > 0 && port < 65536;
}


/*
 * Profiles store a host, not a URL. Restrict the value to practical DNS,
 * mDNS and IPv4 characters so it cannot inject a path, credentials, port or
 * URL scheme into the HTTP and WebSocket endpoint builders.
 */
static bool valid_host(const char *host)
{
    if (!host) {
        return false;
    }

    size_t length =
        strnlen(
            host,
            MOONRAKER_CONFIG_HOST_LENGTH);

    if (length == 0 ||
        length >= MOONRAKER_CONFIG_HOST_LENGTH) {
        return false;
    }

    for (size_t index = 0;
         index < length;
         ++index) {
        unsigned char character =
            (unsigned char)host[index];

        bool alpha_numeric =
            (character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9');

        if (!alpha_numeric &&
            character != '.' &&
            character != '-' &&
            character != '_') {
            return false;
        }
    }

    unsigned char first =
        (unsigned char)host[0];

    unsigned char last =
        (unsigned char)host[length - 1];

    bool first_alpha_numeric =
        (first >= 'a' && first <= 'z') ||
        (first >= 'A' && first <= 'Z') ||
        (first >= '0' && first <= '9');

    bool last_alpha_numeric =
        (last >= 'a' && last <= 'z') ||
        (last >= 'A' && last <= 'Z') ||
        (last >= '0' && last <= '9');

    return first_alpha_numeric &&
           last_alpha_numeric;
}


static bool valid_api_key(const char *api_key)
{
    if (!api_key || !api_key[0]) {
        return true;
    }

    size_t length = strnlen(api_key, MOONRAKER_CONFIG_API_KEY_LENGTH);
    if (length >= MOONRAKER_CONFIG_API_KEY_LENGTH) {
        return false;
    }

    /* Moonraker-generated API keys are URL/JSON-safe opaque tokens. */
    for (size_t index = 0; index < length; ++index) {
        unsigned char character = (unsigned char)api_key[index];
        bool alpha_numeric =
            (character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9');

        if (!alpha_numeric && character != '-' &&
            character != '_' && character != '.') {
            return false;
        }
    }

    return true;
}


static bool valid_camera_stream_url(const char *url)
{
    if (!url || !url[0]) return true;
    size_t length = strnlen(url, MOONRAKER_CONFIG_CAMERA_URL_LENGTH);
    if (length >= MOONRAKER_CONFIG_CAMERA_URL_LENGTH) return false;
    return strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0;
}

static bool valid_profile_index(int profile_index)
{
    return profile_index >= 0 &&
           profile_index < MOONRAKER_CONFIG_MAX_PROFILES;
}


static void profile_key(
    char *output,
    size_t output_size,
    int profile_index,
    const char *field)
{
    snprintf(
        output,
        output_size,
        "p%d_%s",
        profile_index,
        field);
}


static void default_profile_name(
    char *output,
    size_t output_size,
    int profile_index)
{
    snprintf(
        output,
        output_size,
        "Printer %d",
        profile_index + 1);
}


static void clear_profile(
    moonraker_profile_t *profile)
{
    if (!profile) {
        return;
    }

    memset(
        profile,
        0,
        sizeof(*profile));

    profile->port =
        DEFAULT_MOONRAKER_PORT;
}


static void install_default_profile(void)
{
    for (int index = 0;
         index < MOONRAKER_CONFIG_MAX_PROFILES;
         ++index) {
        clear_profile(
            &s_profiles[index]);
    }

    s_profiles[0].configured = true;

    default_profile_name(
        s_profiles[0].name,
        sizeof(s_profiles[0].name),
        0);

    copy_text(
        s_profiles[0].host,
        sizeof(s_profiles[0].host),
        DEFAULT_MOONRAKER_HOST);

    s_profiles[0].port =
        DEFAULT_MOONRAKER_PORT;

    s_active_profile = 0;
}


/* Do not connect to a guessed/default HTTP endpoint after an unreadable load. */
static bool profile_load_failed(void)
{
    s_storage_readable = false;
    for (int index = 0; index < MOONRAKER_CONFIG_MAX_PROFILES; ++index)
        clear_profile(&s_profiles[index]);
    s_active_profile = 0;
    return false;
}


static int first_configured_profile(void)
{
    for (int index = 0;
         index < MOONRAKER_CONFIG_MAX_PROFILES;
         ++index) {
        if (s_profiles[index].configured) {
            return index;
        }
    }

    return -1;
}


static bool profile_valid(
    const moonraker_profile_t *profile)
{
    return profile &&
           profile->configured &&
           profile->name[0] &&
           strnlen(profile->name, sizeof(profile->name)) < sizeof(profile->name) &&
           valid_host(profile->host) &&
           valid_port(profile->port) &&
           valid_api_key(profile->api_key) &&
           valid_camera_stream_url(profile->camera_stream_url);
}


static esp_err_t persist_profile(
    nvs_handle_t handle,
    int profile_index,
    const moonraker_profile_t *profile)
{
    char key[16];

    profile_key(
        key,
        sizeof(key),
        profile_index,
        "used");

    esp_err_t error =
        nvs_set_u8(
            handle,
            key,
            profile && profile->configured
                ? 1
                : 0);

    if (error != ESP_OK) return error;
    if (!profile || !profile->configured) {
        profile_key(key, sizeof(key), profile_index, "key");
        esp_err_t erase_error = nvs_erase_key(handle, key);
        if (erase_error != ESP_OK && erase_error != ESP_ERR_NVS_NOT_FOUND) {
            return erase_error;
        }
        return error;
    }

    profile_key(
        key,
        sizeof(key),
        profile_index,
        "name");

    error =
        nvs_set_str(
            handle,
            key,
            profile->name);

    if (error != ESP_OK) {
        return error;
    }

    profile_key(
        key,
        sizeof(key),
        profile_index,
        "host");

    error =
        nvs_set_str(
            handle,
            key,
            profile->host);

    if (error != ESP_OK) {
        return error;
    }

    profile_key(key, sizeof(key), profile_index, "port");
    error = nvs_set_i32(handle, key, profile->port);
    if (error != ESP_OK) {
        return error;
    }

    profile_key(key, sizeof(key), profile_index, "key");
    error = nvs_set_str(handle, key, profile->api_key);
    if (error != ESP_OK) return error;
    profile_key(key, sizeof(key), profile_index, "cam");
    error = nvs_set_str(handle, key, profile->camera_stream_url);
    if (error != ESP_OK) return error;
    profile_key(key, sizeof(key), profile_index, "tls");
    return nvs_set_u8(handle, key, profile->secure_transport ? 1 : 0);
}


static bool persist_collection_with_new_slot(int new_slot, unsigned connection_changes)
{
    if (!s_storage_readable) {
        ESP_LOGE(TAG, "Profile save refused: saved collection was not fully readable");
        return false;
    }
    if (!valid_profile_index(s_active_profile) ||
        !profile_valid(
            &s_profiles[s_active_profile])) {
        return false;
    }

    nvs_handle_t handle;

    esp_err_t error =
        nvs_open(
            MOONRAKER_NVS_NAMESPACE,
            NVS_READWRITE,
            &handle);

    if (error != ESP_OK) {
        ESP_LOGE(
            TAG,
            "Profile NVS open failed: %s",
            esp_err_to_name(error));

        return false;
    }

    /* Retire stale camera metadata before publishing a reused slot.
     * A failed cleanup must leave the slot unavailable for a new printer. */
    if (error == ESP_OK && new_slot >= 0) error = camera_catalog_erase_slot_metadata(handle, new_slot);
    uint32_t scopes[MOONRAKER_CONFIG_MAX_PROFILES];
    memcpy(scopes, s_preview_scope, sizeof(scopes));
    /* NVS may persist individual keys before the final commit. Retire old
     * previews before writing connection fields, never the other way around. */
    for (int i = 0; error == ESP_OK && i < MOONRAKER_CONFIG_MAX_PROFILES; ++i) {
        if (!(connection_changes & (1u << i))) continue;
        char key[16];
        profile_key(key, sizeof(key), i, "pv");
        if (scopes[i] == UINT32_MAX) continue;
        int32_t next = (int32_t)scopes[i] + 1;
        error = nvs_set_i32(handle, key, next);
        scopes[i] = next == INT32_MAX ? UINT32_MAX : (uint32_t)next;
    }

    if (error == ESP_OK) {
        error = nvs_set_u8(handle, MOONRAKER_SCHEMA_KEY, MOONRAKER_SCHEMA_VALUE);
    }

    if (error == ESP_OK) {
        error =
            nvs_set_u8(
                handle,
                MOONRAKER_ACTIVE_KEY,
                (uint8_t)s_active_profile);
    }

    for (int index = 0;
         error == ESP_OK &&
         index < MOONRAKER_CONFIG_MAX_PROFILES;
         ++index) {
        error =
            persist_profile(
                handle,
                index,
                &s_profiles[index]);
    }

    /*
     * Mirror the active endpoint into the legacy keys. This preserves
     * rollback compatibility with firmware released before profiles.
     */
    if (error == ESP_OK) {
        error =
            nvs_set_str(
                handle,
                "moon_host",
                s_profiles[s_active_profile].host);
    }

    if (error == ESP_OK) {
        error =
            nvs_set_i32(
                handle,
                "moon_port",
                s_profiles[s_active_profile].port);
    }

    if (error == ESP_OK) {
        error =
            nvs_commit(handle);
    }

    nvs_close(handle);

    if (error != ESP_OK) {
        ESP_LOGE(
            TAG,
            "Profile NVS save failed: %s",
            esp_err_to_name(error));

        return false;
    }

    memcpy(s_preview_scope, scopes, sizeof(scopes));
    return true;
}


static bool persist_collection(void)
{
    return persist_collection_with_new_slot(-1, 0);
}


/* Validate the NVS string's returned extent before treating it as C text. */
static esp_err_t read_profile_text(nvs_handle_t handle, const char *key,
    char *out, size_t capacity)
{
    size_t length = capacity;
    esp_err_t error = nvs_get_str(handle, key, out, &length);
    if (error == ESP_OK && (length == 0 || length > capacity ||
        memchr(out, '\0', length) != out + length - 1)) error = ESP_FAIL;
    if (error != ESP_OK) memset(out, 0, capacity);
    return error;
}

static bool load_profile(nvs_handle_t handle, int profile_index)
{
    char key[16];
    int32_t preview_scope = 0;
    profile_key(key, sizeof(key), profile_index, "pv");
    esp_err_t preview_error = nvs_get_i32(handle, key, &preview_scope);
    s_preview_scope[profile_index] = preview_error == ESP_ERR_NVS_NOT_FOUND ? 0 :
        (preview_error == ESP_OK && preview_scope > 0 && preview_scope < INT32_MAX ?
            (uint32_t)preview_scope : UINT32_MAX);
    uint8_t configured = 0;
    profile_key(key, sizeof(key), profile_index, "used");
    esp_err_t error = nvs_get_u8(handle, key, &configured);
    if (error == ESP_ERR_NVS_NOT_FOUND || (error == ESP_OK && configured == 0)) {
        clear_profile(&s_profiles[profile_index]);
        return false;
    }
    if (error != ESP_OK || configured != 1) goto unreadable;
    moonraker_profile_t loaded = {.configured=true,.port=DEFAULT_MOONRAKER_PORT};
    profile_key(key, sizeof(key), profile_index, "name");
    error = read_profile_text(handle, key, loaded.name, sizeof(loaded.name));
    if (error != ESP_OK && error != ESP_ERR_NVS_NOT_FOUND) goto unreadable;
    if (!loaded.name[0]) default_profile_name(loaded.name, sizeof(loaded.name), profile_index);
    profile_key(key, sizeof(key), profile_index, "host");
    if (read_profile_text(handle, key, loaded.host, sizeof(loaded.host)) != ESP_OK ||
        !valid_host(loaded.host)) goto unreadable;
    int32_t port = DEFAULT_MOONRAKER_PORT;
    profile_key(key, sizeof(key), profile_index, "port");
    error = nvs_get_i32(handle, key, &port);
    if (error != ESP_ERR_NVS_NOT_FOUND && (error != ESP_OK || !valid_port(port))) goto unreadable;
    if (error == ESP_OK) loaded.port = (int)port;
    profile_key(key, sizeof(key), profile_index, "key");
    error = read_profile_text(handle, key, loaded.api_key, sizeof(loaded.api_key));
    if ((error != ESP_OK && error != ESP_ERR_NVS_NOT_FOUND) ||
        !valid_api_key(loaded.api_key)) goto unreadable;
    profile_key(key, sizeof(key), profile_index, "cam");
    error = read_profile_text(handle, key, loaded.camera_stream_url, sizeof(loaded.camera_stream_url));
    if ((error != ESP_OK && error != ESP_ERR_NVS_NOT_FOUND) ||
        !valid_camera_stream_url(loaded.camera_stream_url)) goto unreadable;
    uint8_t secure_transport = 0;
    profile_key(key, sizeof(key), profile_index, "tls");
    error = nvs_get_u8(handle, key, &secure_transport);
    /* Missing TLS belongs to older profiles. A read error never enables HTTP. */
    loaded.secure_transport = error != ESP_ERR_NVS_NOT_FOUND &&
        (error != ESP_OK || secure_transport != 0);
    if (error != ESP_ERR_NVS_NOT_FOUND && (error != ESP_OK || secure_transport > 1)) {
        s_storage_readable = false;
        ESP_LOGW(TAG, "Profile %d TLS setting invalid; requiring secure transport", profile_index);
    }
    if (!profile_valid(&loaded)) goto unreadable;
    s_profiles[profile_index] = loaded;
    return true;
unreadable:
    s_storage_readable = false;
    clear_profile(&s_profiles[profile_index]);
    ESP_LOGW(TAG, "Profile %d unreadable; saved collection preserved", profile_index);
    return false;
}


static bool migrate_legacy_config(
    nvs_handle_t handle)
{
    install_default_profile();

    char legacy_host[
        MOONRAKER_CONFIG_HOST_LENGTH] = "";

    size_t host_length =
        sizeof(legacy_host);

    esp_err_t host_error =
        nvs_get_str(
            handle,
            "moon_host",
            legacy_host,
            &host_length);

    int32_t legacy_port =
        DEFAULT_MOONRAKER_PORT;

    esp_err_t port_error =
        nvs_get_i32(
            handle,
            "moon_port",
            &legacy_port);

    if ((host_error != ESP_OK && host_error != ESP_ERR_NVS_NOT_FOUND) ||
        (port_error != ESP_OK && port_error != ESP_ERR_NVS_NOT_FOUND) ||
        (host_error == ESP_OK && (host_length == 0 || host_length > sizeof(legacy_host) ||
         memchr(legacy_host, '\0', host_length) != legacy_host + host_length - 1 ||
         !valid_host(legacy_host))) ||
        (port_error == ESP_OK && !valid_port(legacy_port))) {
        return profile_load_failed();
    }

    if (host_error == ESP_OK &&
        legacy_host[0]) {
        copy_text(
            s_profiles[0].host,
            sizeof(s_profiles[0].host),
            legacy_host);
    }

    if (port_error == ESP_OK &&
        valid_port((int)legacy_port)) {
        s_profiles[0].port =
            (int)legacy_port;
    }

    ESP_LOGI(
        TAG,
        "Migrating legacy Moonraker endpoint to "
        "profile 0: %s:%d",
        s_profiles[0].host,
        s_profiles[0].port);

    return persist_collection();
}


bool moonraker_config_load(void)
{
    memset(s_preview_scope, 0, sizeof(s_preview_scope));
    s_storage_readable = true;
    install_default_profile();

    nvs_handle_t handle;

    esp_err_t error =
        nvs_open(
            MOONRAKER_NVS_NAMESPACE,
            NVS_READWRITE,
            &handle);

    if (error != ESP_OK) {
        ESP_LOGE(
            TAG,
            "Profile NVS load open failed: %s",
            esp_err_to_name(error));

        return profile_load_failed();
    }

    uint8_t schema = 0;

    error =
        nvs_get_u8(
            handle,
            MOONRAKER_SCHEMA_KEY,
            &schema);

    if (error == ESP_ERR_NVS_NOT_FOUND) {
        bool migrated =
            migrate_legacy_config(handle);

        nvs_close(handle);
        if (!migrated) return profile_load_failed();
        return true;
    }
    if (error != ESP_OK || schema != MOONRAKER_SCHEMA_VALUE) {
        nvs_close(handle);
        ESP_LOGE(TAG, "Profile schema unreadable or unsupported; saved profiles preserved");
        return profile_load_failed();
    }

    for (int index = 0;
         index < MOONRAKER_CONFIG_MAX_PROFILES;
         ++index) {
        load_profile(
            handle,
            index);
    }

    uint8_t loaded_active = 0;
    error = nvs_get_u8(handle, MOONRAKER_ACTIVE_KEY, &loaded_active);
    if ((error != ESP_OK && error != ESP_ERR_NVS_NOT_FOUND) ||
        (error == ESP_OK && (!valid_profile_index((int)loaded_active) ||
         !profile_valid(&s_profiles[loaded_active])))) {
        nvs_close(handle);
        return profile_load_failed();
    }
    if (error == ESP_OK &&
        valid_profile_index((int)loaded_active) &&
        profile_valid(
            &s_profiles[loaded_active])) {
        s_active_profile =
            (int)loaded_active;
    } else {
        int first =
            first_configured_profile();

        if (first >= 0) {
            s_active_profile = first;
        }
    }

    nvs_close(handle);

    if (first_configured_profile() < 0) {
        ESP_LOGW(
            TAG,
            "No valid profiles found; saved collection preserved");

        /* Preserve the unreadable collection without publishing a guessed endpoint. */
        return profile_load_failed();
    }

    if (!s_storage_readable) return false;

    ESP_LOGI(
        TAG,
        "Loaded %u printer profile(s); active=%d %s:%d",
        (unsigned)moonraker_config_profile_count(),
        s_active_profile,
        moonraker_config_host(),
        moonraker_config_port());

    return true;
}


const char *moonraker_config_host(void)
{
    return
        s_profiles[s_active_profile].host;
}


int moonraker_config_port(void)
{
    return s_profiles[s_active_profile].port;
}


const char *moonraker_config_api_key(void)
{
    return s_profiles[s_active_profile].api_key;
}


size_t moonraker_config_profile_capacity(void)
{
    return
        MOONRAKER_CONFIG_MAX_PROFILES;
}


size_t moonraker_config_profile_count(void)
{
    size_t count = 0;

    for (int index = 0;
         index < MOONRAKER_CONFIG_MAX_PROFILES;
         ++index) {
        if (profile_valid(
                &s_profiles[index])) {
            ++count;
        }
    }

    return count;
}


int moonraker_config_active_profile_index(void)
{
    return s_active_profile;
}


const char *moonraker_config_active_profile_name(void)
{
    return
        s_profiles[s_active_profile].name;
}


bool moonraker_config_storage_readable(void)
{
    return s_storage_readable;
}

uint32_t moonraker_config_generation(void)
{
    return s_configuration_generation;
}


uint32_t moonraker_config_connection_revision(int index)
{
    return valid_profile_index(index)
        ? __atomic_load_n(&s_connection_revision[index], __ATOMIC_ACQUIRE) : 0;
}

const moonraker_profile_t *moonraker_config_profile(
    int profile_index)
{
    if (!valid_profile_index(profile_index)) {
        return NULL;
    }

    return &s_profiles[profile_index];
}


uint32_t moonraker_config_preview_scope(int index)
{
    return valid_profile_index(index) ? s_preview_scope[index] : UINT32_MAX;
}

bool moonraker_config_select_profile(
    int profile_index)
{
    if (!s_storage_readable) return false;
    if (!valid_profile_index(profile_index) ||
        !profile_valid(
            &s_profiles[profile_index])) {
        return false;
    }

    if (profile_index == s_active_profile) {
        return true;
    }

    int previous_active =
        s_active_profile;

    s_active_profile =
        profile_index;

    if (!persist_collection()) {
        s_active_profile =
            previous_active;

        return false;
    }

    advance_configuration_generation();

    ESP_LOGI(
        TAG,
        "Selected profile %d: %s (%s:%d)",
        s_active_profile,
        moonraker_config_active_profile_name(),
        moonraker_config_host(),
        moonraker_config_port());

    return true;
}


bool moonraker_config_save_profile(
    int profile_index,
    const char *name,
    const char *host,
    int port,
    const char *api_key)
{
    if (!s_storage_readable) return false;
    if (!valid_profile_index(profile_index) ||
        (name && strnlen(name, MOONRAKER_CONFIG_NAME_LENGTH) >= MOONRAKER_CONFIG_NAME_LENGTH) ||
        !valid_host(host) ||
        !valid_port(port) ||
        !valid_api_key(api_key)) {
        return false;
    }

    moonraker_profile_t previous =
        s_profiles[profile_index];

    moonraker_profile_t updated = {
        .configured = true,
        .port = port,
        .secure_transport = previous.secure_transport,
    };

    if (name && name[0]) {
        copy_text(
            updated.name,
            sizeof(updated.name),
            name);
    } else {
        default_profile_name(
            updated.name,
            sizeof(updated.name),
            profile_index);
    }

    copy_text(
        updated.host,
        sizeof(updated.host),
        host);

    copy_text(
        updated.api_key,
        sizeof(updated.api_key),
        api_key);
    copy_text(updated.camera_stream_url, sizeof(updated.camera_stream_url),
        previous.camera_stream_url);

    if (previous.configured &&
        previous.port == updated.port &&
        !strcmp(previous.name, updated.name) &&
        !strcmp(previous.host, updated.host) &&
        !strcmp(previous.api_key, updated.api_key)) return true;

    s_profiles[profile_index] =
        updated;

    unsigned preview_changes = same_connection(&previous, &updated) ? 0 : (1u << profile_index);
    if (!persist_collection_with_new_slot(previous.configured ? -1 : profile_index, preview_changes)) {
        s_profiles[profile_index] =
            previous;

        return false;
    }

    if (profile_index == s_active_profile) {
        advance_configuration_generation();
    }

    if (!same_connection(&previous, &updated)) advance_connection_revision(profile_index);

    ESP_LOGI(
        TAG,
        "Saved profile %d: %s (%s:%d)",
        profile_index,
        updated.name,
        updated.host,
        updated.port);

    return true;
}


bool moonraker_config_set_transport_security(int profile_index, bool secure)
{
    if (!s_storage_readable) return false;
    if (!valid_profile_index(profile_index) || !profile_valid(&s_profiles[profile_index])) return false;
    if (s_profiles[profile_index].secure_transport == secure) return true;
    bool previous = s_profiles[profile_index].secure_transport;
    s_profiles[profile_index].secure_transport = secure;
    if (!persist_collection_with_new_slot(-1, 1u << profile_index)) {
        s_profiles[profile_index].secure_transport = previous;
        return false;
    }
    advance_connection_revision(profile_index);
    if (profile_index == s_active_profile) advance_configuration_generation();
    return true;
}

bool moonraker_config_delete_profile(
    int profile_index)
{
    if (!s_storage_readable) return false;
    if (!valid_profile_index(profile_index) ||
        !s_profiles[profile_index].configured) {
        return false;
    }

    moonraker_profile_t previous_profiles[
        MOONRAKER_CONFIG_MAX_PROFILES];

    memcpy(
        previous_profiles,
        s_profiles,
        sizeof(previous_profiles));

    int previous_active =
        s_active_profile;

    bool active_profile_affected =
        profile_index == previous_active;

    clear_profile(
        &s_profiles[profile_index]);

    int next_active =
        first_configured_profile();

    if (next_active < 0) {
        install_default_profile();
    } else if (profile_index ==
               s_active_profile) {
        s_active_profile =
            next_active;
    }

    unsigned preview_changes = 0;
    for (int i = 0; i < MOONRAKER_CONFIG_MAX_PROFILES; ++i) {
        if (!same_connection(&previous_profiles[i], &s_profiles[i])) preview_changes |= 1u << i;
    }
    if (!persist_collection_with_new_slot(-1, preview_changes)) {
        memcpy(
            s_profiles,
            previous_profiles,
            sizeof(previous_profiles));

        s_active_profile =
            previous_active;

        return false;
    }

    for (int i = 0; i < MOONRAKER_CONFIG_MAX_PROFILES; ++i) {
        if (!same_connection(&previous_profiles[i], &s_profiles[i]))
            advance_connection_revision(i);
    }

    if (active_profile_affected) {
        advance_configuration_generation();
    }

    return true;
}


bool moonraker_config_replace_profiles(
    const moonraker_profile_t *profiles,
    size_t profile_capacity,
    int active_profile_index)
{
    if (!profiles ||
        profile_capacity !=
            MOONRAKER_CONFIG_MAX_PROFILES ||
        !valid_profile_index(
            active_profile_index)) {
        return false;
    }

    int configured_count = 0;

    for (int index = 0;
         index < MOONRAKER_CONFIG_MAX_PROFILES;
         ++index) {
        if (profiles[index].configured) {
            if (!profile_valid(
                    &profiles[index])) {
                return false;
            }

            ++configured_count;
        }
    }

    if (configured_count == 0 ||
        !profiles[
            active_profile_index].configured) {
        return false;
    }

    moonraker_profile_t previous_profiles[
        MOONRAKER_CONFIG_MAX_PROFILES];

    memcpy(
        previous_profiles,
        s_profiles,
        sizeof(previous_profiles));

    int previous_active =
        s_active_profile;

    bool changed =
        previous_active != active_profile_index ||
        memcmp(
            previous_profiles,
            profiles,
            sizeof(previous_profiles)) != 0;

    memcpy(
        s_profiles,
        profiles,
        sizeof(s_profiles));

    s_active_profile =
        active_profile_index;

    bool previous_readable = s_storage_readable;
    s_storage_readable = true;
    unsigned preview_changes = 0;
    for (int i = 0; i < MOONRAKER_CONFIG_MAX_PROFILES; ++i) {
        if (!same_connection(&previous_profiles[i], &s_profiles[i])) preview_changes |= 1u << i;
    }
    if (!persist_collection_with_new_slot(-1, preview_changes)) {
        s_storage_readable = previous_readable;
        memcpy(
            s_profiles,
            previous_profiles,
            sizeof(previous_profiles));

        s_active_profile =
            previous_active;

        return false;
    }

    for (int i = 0; i < MOONRAKER_CONFIG_MAX_PROFILES; ++i) {
        if (!same_connection(&previous_profiles[i], &s_profiles[i]))
            advance_connection_revision(i);
    }

    if (changed) {
        advance_configuration_generation();
    }

    ESP_LOGI(
        TAG,
        "Restored %d configured profiles; active=%d",
        configured_count,
        s_active_profile);

    return true;
}


const char *moonraker_config_camera_stream_url(int profile_index)
{
    const moonraker_profile_t *profile = moonraker_config_profile(profile_index);
    return profile ? profile->camera_stream_url : "";
}

bool moonraker_config_set_camera_stream_url(int profile_index, const char *url)
{
    if (!s_storage_readable) return false;
    if (!valid_profile_index(profile_index) || !profile_valid(&s_profiles[profile_index]) ||
        !valid_camera_stream_url(url)) return false;
    if (!strcmp(s_profiles[profile_index].camera_stream_url, url ? url : "")) return true;
    moonraker_profile_t previous = s_profiles[profile_index];
    copy_text(s_profiles[profile_index].camera_stream_url,
              sizeof(s_profiles[profile_index].camera_stream_url), url);
    if (!persist_collection()) { s_profiles[profile_index] = previous; return false; }
    if (profile_index == s_active_profile) advance_configuration_generation();
    return true;
}
