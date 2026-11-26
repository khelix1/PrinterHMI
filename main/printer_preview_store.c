#include "printer_preview_store.h"

#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "bsp/esp-bsp.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include "moonraker_config_controller.h"
#include "printer_preview_cache.h"
#include "thumbnail_manager.h"
#include "thumbnail_render.h"

#define TAG "printer_preview_store"
#define STORE_DIR "/sdcard/hmi/profile_previews"
#define PREVIEW_WIDTH 286
#define PREVIEW_HEIGHT 215
#define PREVIEW_MAX_BYTES (512u * 1024u)

/* SD claims never block the display owner. Restore scheduling state is
 * owned by the runtime worker; other callers only raise reset/erase requests. */
static bool s_io_busy[MOONRAKER_CONFIG_MAX_PROFILES];
static uint32_t s_erase_revision[MOONRAKER_CONFIG_MAX_PROFILES];
static uint32_t s_erased_revision[MOONRAKER_CONFIG_MAX_PROFILES]; /* SD claim */
static uint32_t s_reset_revision;
static uint32_t s_seen_reset, s_generation;
static bool s_attempted[MOONRAKER_CONFIG_MAX_PROFILES];
static int s_next_profile;
static bool s_last_sd_available;

static bool valid_index(int index)
{
    return index >= 0 && index < MOONRAKER_CONFIG_MAX_PROFILES;
}


static void make_path(
    int profile_index,
    const char *suffix,
    char *out,
    size_t out_size)
{
    snprintf(
        out,
        out_size,
        STORE_DIR "/profile_%d.%s",
        profile_index,
        suffix);
}


/* Metadata is SD-card input. Reject incomplete/overlong lines before parsing. */
static bool read_metadata_line(FILE *input, char *text, size_t size)
{
    if (!fgets(text, size, input)) return false;
    size_t length = strlen(text);
    if (!length || text[length - 1] != '\n') return false;
    text[--length] = '\0';
    if (length && text[length - 1] == '\r') text[--length] = '\0';
    return true;
}

static bool read_number(FILE *input, unsigned max, unsigned *out)
{
    char text[16];
    if (!read_metadata_line(input, text, sizeof(text)) || !text[0]) return false;
    unsigned n = 0;
    for (size_t i = 0; text[i]; ++i) {
        if (text[i] < '0' || text[i] > '9') return false;
        unsigned digit = (unsigned)(text[i] - '0');
        if (n > (max - digit) / 10) return false;
        n = n * 10 + digit;
    }
    *out = n;
    return true;
}

static bool read_identity(FILE *input,
    char *host, size_t host_size, int *port, char *file, size_t file_size)
{
    unsigned parsed;
    if (!read_metadata_line(input, host, host_size) || !host[0] ||
        !read_number(input, 65535, &parsed) || !parsed ||
        !read_metadata_line(input, file, file_size) || !file[0]) return false;
    *port = (int)parsed;
    return true;
}

static bool is_png(const uint8_t *png, size_t size)
{
    static const uint8_t signature[] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    return png && size >= sizeof(signature) && !memcmp(png, signature, sizeof(signature));
}

static bool claim_io(int index)
{
    return !__atomic_exchange_n(&s_io_busy[index], true, __ATOMIC_ACQUIRE);
}

static void release_io(int index)
{
    __atomic_store_n(&s_io_busy[index], false, __ATOMIC_RELEASE);
}

static uint32_t erase_revision(int index)
{
    return __atomic_load_n(&s_erase_revision[index], __ATOMIC_ACQUIRE);
}

/* Called only by the SD claim owner, outside the display lock. */
static bool erase_if_needed(int index, uint32_t revision)
{
    if (s_erased_revision[index] == revision) return true;
    const char *suffixes[] = {"bin", "bak", "bin.tmp", "meta", "png", "meta.tmp", "png.tmp", "png.tmp.tmp"};
    for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); ++i) {
        char path[96];
        make_path(index, suffixes[i], path, sizeof(path));
        if (remove(path) != 0 && errno != ENOENT) return false;
    }
    s_erased_revision[index] = revision;
    return true;
}

void printer_preview_store_reset_restore(void)
{
    __atomic_add_fetch(&s_reset_revision, 1, __ATOMIC_RELEASE);
}

void printer_preview_store_invalidate(int index)
{
    if (!valid_index(index)) return;
    __atomic_add_fetch(&s_erase_revision[index], 1, __ATOMIC_RELEASE);
    printer_preview_store_reset_restore();
}

static bool store_identity_current(int index, const char *host, int port,
    uint32_t connection_revision, uint32_t epoch, uint32_t *scope)
{
    if (!bsp_display_lock(50)) return false;
    const moonraker_profile_t *profile = moonraker_config_profile(index);
    uint32_t live_scope = moonraker_config_preview_scope(index);
    bool current = live_scope != UINT32_MAX && erase_revision(index) == epoch &&
        moonraker_config_connection_revision(index) == connection_revision &&
        profile && profile->configured && !strcmp(profile->host, host) && profile->port == port;
    if (current) *scope = live_scope;
    bsp_display_unlock();
    return current;
}

/* Prefer replacement rename. FatFS can require the destination to be absent.
 * Preserve the previous complete record across that rename gap. */
static bool commit_record(const char *temporary, const char *path, const char *backup)
{
    if (rename(temporary, path) == 0) return true;
    if (errno != EEXIST) return false;
    struct stat info;
    if (stat(path, &info) != 0 || !S_ISREG(info.st_mode)) return false;
    if (remove(backup) != 0 && errno != ENOENT) return false;
    if (rename(path, backup) != 0) return false;
    if (rename(temporary, path) == 0) return true;
    (void)rename(backup, path);
    return false;
}

bool printer_preview_store_store_png(
    int index, const char *host, int port, const char *file,
    const uint8_t *png, size_t size, uint32_t connection_revision)
{
    if (!valid_index(index) || !host || !host[0] ||
        strnlen(host, MOONRAKER_CONFIG_HOST_LENGTH) >= MOONRAKER_CONFIG_HOST_LENGTH ||
        strchr(host, '\n') || strchr(host, '\r') || port < 1 || port > 65535 ||
        !file || !file[0] || strnlen(file, 160) >= 160 ||
        strchr(file, '\n') || strchr(file, '\r') ||
        size > PREVIEW_MAX_BYTES || !is_png(png, size) || !claim_io(index)) return false;

    uint32_t epoch = erase_revision(index);
    uint32_t scope;
    bool committed = false;
    if (!store_identity_current(index, host, port, connection_revision, epoch, &scope) ||
        !erase_if_needed(index, epoch)) goto finished;
    mkdir("/sdcard/hmi", 0775);
    mkdir(STORE_DIR, 0775);

    char path[96], temporary[96], backup[96];
    make_path(index, "bin", path, sizeof(path));
    make_path(index, "bin.tmp", temporary, sizeof(temporary));
    make_path(index, "bak", backup, sizeof(backup));
    FILE *stream = fopen(temporary, "wb");
    if (!stream) goto finished;
    bool written = fprintf(stream, "PRINTERHMI_PREVIEW_V3\n%u\n%s\n%d\n%s\n%u\n",
        (unsigned)scope, host, port, file, (unsigned)size) > 0 &&
        fwrite(png, 1, size, stream) == size &&
        fflush(stream) == 0 && fsync(fileno(stream)) == 0;
    if (fclose(stream) != 0) written = false;
    uint32_t current_scope;
    if (written && store_identity_current(index, host, port, connection_revision, epoch, &current_scope)
        && current_scope == scope) {
        committed = commit_record(temporary, path, backup);
        if (committed) {
            char legacy[96];
            (void)remove(backup);
            make_path(index, "meta", legacy, sizeof(legacy));
            (void)remove(legacy);
            make_path(index, "png", legacy, sizeof(legacy));
            (void)remove(legacy);
        }
    }
    if (!committed) (void)remove(temporary);
finished:
    release_io(index);
    return committed;
}

/* All pathname reads are serialized with publication and deferred erases. */
static bool load_record(int index, const char *expected_host, int expected_port, uint32_t scope,
    char *file, size_t file_size, uint8_t **png, size_t *png_size, bool *retry)
{
    char path[96], host[MOONRAKER_CONFIG_HOST_LENGTH + 1];
    const char *suffixes[] = {"bin", "bak", "meta"};
    bool modern_present = false;
    for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); ++i) {
        bool legacy = i == 2;
        if (legacy && (modern_present || scope != 0)) break;
        make_path(index, suffixes[i], path, sizeof(path));
        FILE *stream = fopen(path, "rb");
        if (!stream) {
            if (errno != ENOENT) {
                *retry = true;
                if (!legacy) modern_present = true;
            }
            continue;
        }
        if (!legacy) modern_present = true;
        char magic[40];
        unsigned stored_scope = 0;
        int port = 0;
        bool valid = read_metadata_line(stream, magic, sizeof(magic));
        if (valid && !legacy && !strcmp(magic, "PRINTERHMI_PREVIEW_V3")) {
            valid = read_number(stream, INT32_MAX - 1, &stored_scope) && stored_scope == scope;
        } else {
            valid = valid && scope == 0 &&
                !strcmp(magic, legacy ? "PRINTERHMI_PREVIEW_V1" : "PRINTERHMI_PREVIEW_V2");
        }
        valid = valid && read_identity(stream, host, sizeof(host), &port, file, file_size) &&
            !strcmp(expected_host, host) && expected_port == port && strlen(file) < 160;
        if (legacy) {
            valid = valid && fgetc(stream) == EOF && !ferror(stream);
            fclose(stream);
            if (!valid) return false;
            make_path(index, "png", path, sizeof(path));
            return thumbnail_manager_load_cache_file(path, png, png_size);
        }
        unsigned size = 0;
        uint8_t *data = NULL;
        if (valid && read_number(stream, PREVIEW_MAX_BYTES, &size) && size >= 8) {
            data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!data) *retry = true;
            valid = data && fread(data, 1, size, stream) == size &&
                fgetc(stream) == EOF && !ferror(stream) && is_png(data, size);
        } else {
            valid = false;
        }
        fclose(stream);
        if (valid) {
            *png = data;
            *png_size = size;
            return true;
        }
        heap_caps_free(data);
    }
    return false;
}


static bool restore_profile(int profile_index, bool *retry)
{
    *retry = false;
    /* Cache descriptors and profile fields belong to the display owner.
     * Keep SD I/O outside this lock, then recheck ownership before publishing. */
    if (!bsp_display_lock(50)) {
        *retry = true;
        return false;
    }
    const moonraker_profile_t *profile = moonraker_config_profile(profile_index);
    bool configured = profile && profile->configured;
    bool cached = configured && printer_preview_cache_image(profile_index, NULL, NULL);
    char expected_host[MOONRAKER_CONFIG_HOST_LENGTH] = "";
    int expected_port = 0;
    uint32_t generation = moonraker_config_generation();
    uint32_t connection_revision = moonraker_config_connection_revision(profile_index);
    uint32_t scope = moonraker_config_preview_scope(profile_index);
    if (configured) {
        strlcpy(expected_host, profile->host, sizeof(expected_host));
        expected_port = profile->port;
    }
    bsp_display_unlock();
    if (!claim_io(profile_index)) {
        *retry = true;
        return false;
    }
    uint32_t epoch = erase_revision(profile_index);
    bool erased = erase_if_needed(profile_index, epoch);
    char file[161] = "";
    uint8_t *png = NULL;
    size_t png_size = 0;
    bool loaded = erased && configured && !cached && scope != UINT32_MAX &&
        load_record(profile_index, expected_host, expected_port, scope,
            file, sizeof(file), &png, &png_size, retry);
    release_io(profile_index);
    if (!erased) *retry = true;
    if (!loaded) return cached;

    bool installed = false;
    bool already_cached = false;
#if LV_USE_LODEPNG
    /* Persistent snapshots written by this module contain PNGs only. */
    uint16_t *pixels = heap_caps_malloc(PREVIEW_WIDTH * PREVIEW_HEIGHT * sizeof(*pixels),
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    int width = 0, height = 0;
    bool rendered = pixels && thumbnail_render_png_rgb565_aspect(png, png_size, pixels,
        PREVIEW_WIDTH, PREVIEW_HEIGHT, &width, &height);
    if (!pixels) *retry = true;
    if (rendered && bsp_display_lock(1000)) {
#else
    if (bsp_display_lock(1000)) {
#endif
        if (epoch == erase_revision(profile_index) &&
            generation == moonraker_config_generation() &&
            scope == moonraker_config_preview_scope(profile_index) &&
            connection_revision == moonraker_config_connection_revision(profile_index)) {
            already_cached = printer_preview_cache_image(profile_index, NULL, NULL) != NULL;
#if LV_USE_LODEPNG
            installed = already_cached || printer_preview_cache_take_pixels(
                profile_index, expected_host, expected_port, file, &pixels, width, height);
#else
            installed = already_cached || printer_preview_cache_publish_png(
                profile_index, expected_host, expected_port, file, png, png_size,
                PREVIEW_WIDTH, PREVIEW_HEIGHT);
#endif
        } else {
            *retry = true;
        }
        bsp_display_unlock();
#if LV_USE_LODEPNG
    } else if (rendered) {
#else
    } else {
#endif
        *retry = true;
    }
#if LV_USE_LODEPNG
    heap_caps_free(pixels);
#endif

    heap_caps_free(png);

    if (installed && !already_cached) {
        ESP_LOGI(
            TAG,
            "Profile %d preview restored: %s",
            profile_index + 1,
            file);
    }

    return installed;
}


void printer_preview_store_restore_one(bool sd_available)
{
    uint32_t generation = moonraker_config_generation();

    uint32_t reset = __atomic_load_n(&s_reset_revision, __ATOMIC_ACQUIRE);
    if (generation != s_generation || reset != s_seen_reset ||
        (sd_available && !s_last_sd_available)) {
        memset(s_attempted, 0, sizeof(s_attempted));
        s_next_profile = 0;
        s_generation = generation;
        s_seen_reset = reset;
    }

    s_last_sd_available = sd_available;
    if (!sd_available) return;

    for (int count = 0;
         count < MOONRAKER_CONFIG_MAX_PROFILES;
         ++count) {
        int index = s_next_profile;
        s_next_profile =
            (s_next_profile + 1) % MOONRAKER_CONFIG_MAX_PROFILES;

        if (s_attempted[index]) continue;

        bool retry = false;
        restore_profile(index, &retry);
        s_attempted[index] = !retry;
        return;
    }
}
