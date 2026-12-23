#include "files_page_controller.h"

#include "moonraker.h"
#include "printer_files.h"
#include "files_row_preview.h"
#include "ui_files.h"
#include "ui_theme.h"
#include "moonraker_live_websocket.h"
#include "moonraker_config_controller.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <ctype.h>

#define FILES_PAGE_LIST_CAPACITY PRINTER_FILES_LIST_CAPACITY
#define FILES_PAGE_ENTRY_CAPACITY 64

static const char *TAG = "files_page_controller";

typedef enum {
    FILE_SORT_NAME = 0,
    FILE_SORT_NEWEST,
    FILE_SORT_SIZE,
} file_sort_mode_t;

static printer_file_entry_t *s_entries;
static size_t s_entry_count;
static bool s_index_ready, s_index_sd_available;
static lv_obj_t *s_index_page;
static uint32_t s_files_generation;
static char s_folder[PRINTER_FILES_MAX_PATH];
static char s_search[64];
static file_sort_mode_t s_sort_mode;

static void files_page_controller_preview_ready(
    const char *file,
    const lv_image_dsc_t *image)
{
    ui_files_set_file_thumbnail(file, image);
}

void files_page_controller_request_preview(const char *path)
{
    files_row_preview_request(path);
}

static bool contains_ci(const char *text, const char *needle)
{
    if (!needle || !needle[0]) return true;
    if (!text) return false;
    for (; *text; ++text) {
        const char *a = text;
        const char *b = needle;
        while (*a && *b &&
               tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
            ++a;
            ++b;
        }
        if (!*b) return true;
    }
    return false;
}

static int compare_name(const void *left, const void *right)
{
    const printer_file_entry_t *a = *(const printer_file_entry_t * const *)left;
    const printer_file_entry_t *b = *(const printer_file_entry_t * const *)right;
    int order = strcasecmp(a->path, b->path);
    return order ? order : strcmp(a->path, b->path);
}

static int compare_newest(const void *left, const void *right)
{
    const printer_file_entry_t *a = *(const printer_file_entry_t * const *)left;
    const printer_file_entry_t *b = *(const printer_file_entry_t * const *)right;
    return a->modified < b->modified ? 1 : (a->modified > b->modified ? -1 : compare_name(left, right));
}

static int compare_size(const void *left, const void *right)
{
    const printer_file_entry_t *a = *(const printer_file_entry_t * const *)left;
    const printer_file_entry_t *b = *(const printer_file_entry_t * const *)right;
    return a->size < b->size ? 1 : (a->size > b->size ? -1 : compare_name(left, right));
}

typedef struct {
    const char *path;
    size_t length;
} folder_span_t;

static int compare_folder_name(const void *left, const void *right)
{
    const folder_span_t *a = left;
    const folder_span_t *b = right;
    size_t common = a->length < b->length ? a->length : b->length;
    int order = strncasecmp(a->path, b->path, common);
    if (order) return order;
    if (a->length != b->length) return a->length < b->length ? -1 : 1;
    return memcmp(a->path, b->path, common);
}

static void reconcile_folder(void)
{
    /* A full index may have omitted files from this folder. */
    if (s_entry_count >= FILES_PAGE_ENTRY_CAPACITY) return;
    while (s_folder[0]) {
        size_t length = strlen(s_folder);
        for (size_t i = 0; i < s_entry_count; ++i) {
            const char *path = s_entries[i].path;
            if (strncmp(path, s_folder, length) == 0 && path[length] == '/') return;
        }
        char *slash = strrchr(s_folder, '/');
        if (slash) *slash = '\0';
        else s_folder[0] = '\0';
    }
}

static void render_entries_impl(bool clear_rows)
{
    if (!s_index_ready || s_index_page != ui_files_get_popup() ||
        s_files_generation != moonraker_config_generation()) return;
    if (clear_rows) ui_files_clear_rows();
    ui_files_set_breadcrumb(s_folder);
    ui_files_set_search_text(s_search);
    ui_files_set_sort_text(
        s_sort_mode == FILE_SORT_NEWEST ? "NEWEST" :
        s_sort_mode == FILE_SORT_SIZE ? "SIZE" : "NAME");

    printer_file_entry_t *visible[FILES_PAGE_ENTRY_CAPACITY];
    size_t visible_count = 0;
    folder_span_t folders[FILES_PAGE_ENTRY_CAPACITY];
    size_t folder_count = 0;
    size_t prefix_length = strlen(s_folder);

    for (size_t i = 0; i < s_entry_count; ++i) {
        const char *path = s_entries[i].path;

        /* Search is library-wide so files inside folders are discoverable. */
        if (s_search[0]) {
            if (contains_ci(path, s_search) &&
                visible_count < FILES_PAGE_ENTRY_CAPACITY) {
                visible[visible_count++] = &s_entries[i];
            }
            continue;
        }

        if (prefix_length) {
            if (strncmp(path, s_folder, prefix_length) != 0 ||
                path[prefix_length] != '/') continue;
            path += prefix_length + 1;
        }

        const char *slash = strchr(path, '/');
        if (slash) {
            if (slash == path) continue;
            const char *full_path = s_entries[i].path;
            size_t length = (size_t)(slash - full_path);
            bool duplicate = false;
            for (size_t f = 0; f < folder_count; ++f) {
                if (folders[f].length == length &&
                    memcmp(folders[f].path, full_path, length) == 0) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) folders[folder_count++] = (folder_span_t){full_path, length};
        } else {
            visible[visible_count++] = &s_entries[i];
        }
    }

    qsort(folders, folder_count, sizeof(folders[0]), compare_folder_name);
    qsort(visible, visible_count, sizeof(visible[0]),
          s_sort_mode == FILE_SORT_NEWEST ? compare_newest :
          s_sort_mode == FILE_SORT_SIZE ? compare_size : compare_name);

    int y = 0;
    for (size_t i = 0; i < folder_count; ++i) {
        char full_path[PRINTER_FILES_MAX_PATH];
        memcpy(full_path, folders[i].path, folders[i].length);
        full_path[folders[i].length] = '\0';
        ui_files_add_folder_button(full_path + (prefix_length ? prefix_length + 1 : 0),
                                   full_path, y);
        y += ui_theme_density_metric(66, 78, 90);
    }
    for (size_t i = 0; i < visible_count; ++i) {
        ui_files_add_file_entry(visible[i]->path,
                                    visible[i]->size,
                                    visible[i]->modified,
                                    y);
        y += ui_theme_density_metric(88, 106, 118);
    }

    if (folder_count == 0 && visible_count == 0) {
        ui_files_set_status(
            s_search[0] ? "No files match the current search."
                        : (s_folder[0] ? "No files found in this folder."
                                         : "No files found in Moonraker gcodes root."));
    } else {
        ui_files_set_status("");
    }
}

static void render_entries(void)
{
    render_entries_impl(true);
}

void files_page_controller_set_search(const char *query)
{
    const char *start = query ? query : "";
    while (*start && isspace((unsigned char)*start)) start++;

    size_t length = strlen(start);
    while (length && isspace((unsigned char)start[length - 1])) length--;
    if (length >= sizeof(s_search)) length = sizeof(s_search) - 1;

    if (strlen(s_search) == length && !strncmp(s_search, start, length)) return;
    memcpy(s_search, start, length);
    s_search[length] = '\0';
    render_entries();
}

void files_page_controller_cycle_sort(void)
{
    s_sort_mode = (file_sort_mode_t)((s_sort_mode + 1) % 3);
    render_entries();
}

void files_page_controller_open_folder(const char *path)
{
    char next[sizeof(s_folder)];
    int length = snprintf(next, sizeof(next), "%s", path ? path : "");
    if (length < 0 || (size_t)length >= sizeof(next)) return;
    if (!strcmp(s_folder, next)) return;
    memcpy(s_folder, next, strlen(next) + 1);
    render_entries();
}

void files_page_controller_up_folder(void)
{
    /* Search spans the library; Up first returns to the current folder. */
    if(s_search[0]) {s_search[0]=0;render_entries();return;}
    if (!s_folder[0]) return;
    char *slash = strrchr(s_folder, '/');
    if (slash) *slash = '\0';
    else s_folder[0] = '\0';
    render_entries();
}

typedef struct {
    char host[MOONRAKER_CONFIG_HOST_LENGTH];
    char api_key[MOONRAKER_CONFIG_API_KEY_LENGTH];
    int port;
    uint32_t generation;
    uint32_t request;
    bool sd_available;
    lv_obj_t *page;
    printer_file_entry_t *entries;
    int entry_count;
    bool fetched;
    bool out_of_memory;
    int http_code;
    esp_err_t error;
} files_load_job_t;

static QueueHandle_t s_load_results;
static lv_timer_t *s_load_timer;
static files_load_job_t *s_pending_load;
static bool s_load_busy;
static uint32_t s_load_request;

static void files_load_free(files_load_job_t *job)
{
    if (!job) return;
    heap_caps_free(job->entries);
    heap_caps_free(job);
}

/* Moonraker's enumeration order is separate from the UI sort order. */
static int compare_index_entry(const void *left, const void *right)
{
    const printer_file_entry_t *a = left, *b = right;
    int path = strcmp(a->path, b->path);
    if (path) return path;
    if (a->modified != b->modified) return a->modified < b->modified ? -1 : 1;
    return a->size < b->size ? -1 : a->size > b->size;
}

static bool files_access_denied(int http_code)
{
    return http_code == 401 || http_code == 403;
}

static void files_load_worker(void *argument)
{
    files_load_job_t *job = argument;
    char *body = heap_caps_malloc(FILES_PAGE_LIST_CAPACITY,
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!body) body = heap_caps_malloc(FILES_PAGE_LIST_CAPACITY, MALLOC_CAP_8BIT);
    job->out_of_memory = !body;
    job->error = ESP_FAIL;
    if (body) {
        for (int attempt = 0; attempt < 3 && !job->fetched; ++attempt) {
            if (job->generation != moonraker_config_generation() ||
                job->request != __atomic_load_n(&s_load_request, __ATOMIC_RELAXED)) break;
            memset(body, 0, FILES_PAGE_LIST_CAPACITY);
            job->fetched = moonraker_fetch_file_list(
                job->host, job->port, job->api_key, body,
                FILES_PAGE_LIST_CAPACITY, &job->http_code, &job->error);
            if (files_access_denied(job->http_code)) break;
            if (!job->fetched && attempt < 2) vTaskDelay(pdMS_TO_TICKS(180));
        }
        if (job->fetched && job->generation == moonraker_config_generation() &&
            job->request == __atomic_load_n(&s_load_request, __ATOMIC_RELAXED)) {
            job->entries = heap_caps_calloc(FILES_PAGE_ENTRY_CAPACITY, sizeof(*job->entries),
                                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!job->entries)
                job->entries = heap_caps_calloc(FILES_PAGE_ENTRY_CAPACITY, sizeof(*job->entries),
                                                MALLOC_CAP_8BIT);
            job->out_of_memory = !job->entries;
            if (job->entries) {
                job->entry_count = printer_files_parse_entries(body, job->entries, FILES_PAGE_ENTRY_CAPACITY);
                if (job->entry_count > 1)
                    qsort(job->entries, (size_t)job->entry_count, sizeof(*job->entries), compare_index_entry);
            }
        }
        heap_caps_free(body);
    }
    /* One worker owns one result slot; LVGL consumes before launching another. */
    (void)xQueueSend(s_load_results, &job, portMAX_DELAY);
    vTaskDelete(NULL);
}

static void files_load_poll(lv_timer_t *timer);

static bool files_load_launch(files_load_job_t *job)
{
    if (!s_load_results) s_load_results = xQueueCreate(1, sizeof(job));
    if (!s_load_results) return false;
    const bool needs_timer = s_load_timer == NULL;
    if (needs_timer) s_load_timer = lv_timer_create(files_load_poll, 50, NULL);
    if (!s_load_timer) return false;
    s_load_busy = true;
    if (xTaskCreatePinnedToCoreWithCaps(files_load_worker, "files_load", 8192,
            job, 3, NULL, 0,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        s_load_busy = false;
        if (needs_timer) {
            lv_timer_delete(s_load_timer);
            s_load_timer = NULL;
        }
        return false;
    }
    return true;
}

static bool current_index_visible(void)
{
    return s_index_ready && s_index_page && s_index_page == ui_files_get_popup() &&
        s_files_generation == moonraker_config_generation();
}

static void files_load_status(const char *message, const char *cached_notice)
{
    if (current_index_visible()) {
        ui_files_set_refresh_notice(cached_notice);
    } else {
        ui_files_set_status(message);
    }
}

static bool file_index_matches(const files_load_job_t *job)
{
    if (!current_index_visible() || s_index_sd_available != job->sd_available ||
        s_entry_count != (size_t)job->entry_count) return false;
    for (size_t i = 0; i < s_entry_count; ++i) {
        const printer_file_entry_t *left = &s_entries[i], *right = &job->entries[i];
        if (strcmp(left->path, right->path) || left->size != right->size ||
            left->modified != right->modified) return false;
    }
    return true;
}

static void files_drop_index(void)
{
    s_index_ready = false;
    s_index_page = NULL;
    s_entry_count = 0;
    heap_caps_free(s_entries);
    s_entries = NULL;
    files_row_preview_suspend();
}

static void files_page_closed(void)
{
    (void)__atomic_add_fetch(&s_load_request, 1, __ATOMIC_RELAXED);
    files_load_free(s_pending_load);
    s_pending_load = NULL;
    files_drop_index();
}

static void files_load_publish(files_load_job_t *job)
{
    if (job->out_of_memory) {
        files_load_status("Not enough memory to load files. Tap Refresh to try again.",
                          "Low memory - showing last list");
        return;
    }
    if (!job->fetched) {
        if (files_access_denied(job->http_code)) {
            files_load_status("Access denied. Check the printer profile credentials, then tap Refresh.",
                              "Access denied - showing last list");
        } else {
            files_load_status(job->http_code <= 0
                ? "The file list request did not complete. Check the printer connection, then tap Refresh."
                : "The printer did not provide a file list. Tap Refresh to try again.",
                "Request failed - showing last list");
        }
        return;
    }
    if (!job->entries || job->entry_count < 0) {
        files_load_status("Invalid file list received. Refresh to retry.",
                          "Invalid list - showing last list");
        return;
    }
    ui_files_set_refresh_notice("");
    if (file_index_matches(job)) {
        files_row_preview_retry_failed();
        ui_files_retry_missing_previews();
        return;
    }
    const bool preserve_view = current_index_visible();
    int32_t scroll_y = preserve_view ? ui_files_list_scroll_y() : 0;
    char previous_folder[sizeof(s_folder)];
    memcpy(previous_folder, s_folder, sizeof(previous_folder));

    /* Detach old row images before replacing preview slot ownership. */
    ui_files_clear_rows();
    heap_caps_free(s_entries);
    s_entries = job->entries;
    job->entries = NULL; /* The UI now owns the published index. */
    s_entry_count = (size_t)job->entry_count;
    reconcile_folder();
    files_row_preview_begin(job->host, job->port, job->api_key,
                            job->sd_available, s_entries, s_entry_count,
                            files_page_controller_preview_ready);
    s_index_ready = true;
    s_index_page = job->page;
    s_index_sd_available = job->sd_available;
    render_entries_impl(false);
    if (preserve_view && (!strcmp(previous_folder, s_folder) || s_search[0]))
        ui_files_restore_list_scroll(scroll_y);
}

static void files_load_poll(lv_timer_t *timer)
{
    /* Embedded previews own their widgets independently from file rows.
     * Actual confirmation/details modals still defer list publication. */
    if(ui_files_get_popup() && !ui_files_can_refresh_rows())return;
    files_load_job_t *job = NULL;
    if (xQueueReceive(s_load_results, &job, 0) == pdPASS) {
        s_load_busy = false;
        if (job->generation == moonraker_config_generation() &&
            job->request == s_load_request && job->page == ui_files_get_popup() &&
            job->page) files_load_publish(job);
        files_load_free(job);
    }
    if (!s_load_busy && s_pending_load) {
        job = s_pending_load;
        s_pending_load = NULL;
        if (job->generation != moonraker_config_generation() ||
            job->request != s_load_request || job->page != ui_files_get_popup() || !job->page) files_load_free(job);
        else if (!files_load_launch(job)) {
            files_load_free(job);
            files_load_status("Could not start loading files. Tap Refresh to try again.",
                              "Could not start - showing last list");
        }
    }
    if (!s_load_busy && !s_pending_load) {
        s_load_timer = NULL;
        lv_timer_delete(timer);
    }
}

void files_page_controller_reload(
    bool wifi_connected, bool moonraker_connected, bool sd_available,
    const char *host, int port, const char *api_key)
{
    lv_obj_t *page = ui_files_get_popup();
    if (!page) return;
    if (!current_index_visible()) {
        ui_files_clear_rows();
        files_drop_index();
        ui_files_set_refresh_notice("");
    }
    (void)__atomic_add_fetch(&s_load_request, 1, __ATOMIC_RELAXED);
    ui_files_set_close_callback(files_page_closed);
    const uint32_t generation = moonraker_config_generation();
    if (s_files_generation != generation) {
        s_files_generation = generation;
        s_folder[0] = s_search[0] = '\0';
        ui_files_set_breadcrumb(s_folder);
        ui_files_set_search_text(s_search);
    }
    files_load_free(s_pending_load);
    s_pending_load = NULL;
    if (!wifi_connected) {
        files_load_status("Wi-Fi offline. Connect the tablet to Wi-Fi, then tap Refresh.",
                          "Wi-Fi offline - showing last list");
        return;
    }
    if (!moonraker_connected) {
        files_load_status("Printer offline. Check the active printer, then tap Refresh.",
                          "Printer offline - showing last list");
        return;
    }
    if (!host || !host[0]) {
        files_load_status("Printer host is not configured. Set the address in Printers, then tap Refresh.",
                          "No printer host - showing last list");
        return;
    }
    ui_files_set_browser_callbacks(files_page_controller_set_search,
        files_page_controller_cycle_sort, files_page_controller_open_folder,
        files_page_controller_up_folder);
    files_load_job_t *job = heap_caps_calloc(1, sizeof(*job),
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!job) {
        files_load_status("Not enough memory to load files. Tap Refresh to try again.",
                          "Low memory - showing last list");
        return;
    }
    snprintf(job->host, sizeof(job->host), "%s", host);
    snprintf(job->api_key, sizeof(job->api_key), "%s", api_key ? api_key : "");
    job->port = port;
    job->generation = generation;
    job->request = s_load_request;
    job->page = page;
    job->sd_available = sd_available;
    files_load_status("Loading files...", "Refreshing");
    if (s_load_busy) s_pending_load = job;
    else if (!files_load_launch(job)) {
        files_load_free(job);
        files_load_status("Could not start loading files. Tap Refresh to try again.",
                          "Could not start - showing last list");
    }
}

void files_page_controller_process_live_notification(void)
{
    if (!moonraker_live_websocket_file_change_pending()) {
        return;
    }

    if (!ui_files_get_popup()) {
        /*
         * Opening Files always performs a fresh HTTP reload, so a notification
         * received while the page is hidden does not need to remain pending.
         */
        (void)moonraker_live_websocket_take_file_change();
        return;
    }

    if (s_load_busy || s_pending_load || !ui_files_can_refresh_rows()) {
        /*
         * Coalesce server changes while a load is in flight, or while a
         * modal or touch owns the list. The notification remains pending.
         */
        return;
    }

    if (!moonraker_live_websocket_take_file_change()) {
        return;
    }

    ESP_LOGI(TAG, "WS_FILELIST_REFRESH visible Files page");
    ui_files_refresh();
}
