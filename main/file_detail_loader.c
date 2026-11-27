#include "file_detail_loader.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lvgl.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "moonraker.h"
#include "moonraker_config_controller.h"
#include "printer_files.h"
#include "thumbnail_manager.h"

#define DETAIL_METADATA_BODY_SIZE 8192

typedef struct {
    char host[MOONRAKER_CONFIG_HOST_LENGTH];
    char api_key[MOONRAKER_CONFIG_API_KEY_LENGTH];
    char file[PRINTER_FILES_MAX_PATH];
    int port;
    uint32_t generation;
    uint32_t profile_generation;
    file_detail_loader_ready_cb_t ready_cb;
    char metadata[1024];
    char thumbnail[192];
    files_preview_revision_t revision;
    bool ok;
} detail_job_t;

static portMUX_TYPE s_generation_lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t s_generation;
static detail_job_t *s_completed;
/* The caller and LVGL timer own the waiting slot. The worker alone releases
 * its running slot, even after the selected file has changed. */
static detail_job_t *s_waiting;
static bool s_worker_busy;
static lv_timer_t *s_poll_timer;
static uint32_t s_poll_profile;

static bool generation_current(uint32_t generation)
{
    taskENTER_CRITICAL(&s_generation_lock);
    bool current = generation == s_generation;
    taskEXIT_CRITICAL(&s_generation_lock);
    return current;
}

static void free_job(detail_job_t *job)
{
    if (!job) return;
    volatile char *key = job->api_key;
    for (size_t i = 0; i < sizeof(job->api_key); ++i) key[i] = 0;
    heap_caps_free(job);
}

static bool worker_busy(void)
{
    taskENTER_CRITICAL(&s_generation_lock);
    bool busy = s_worker_busy;
    taskEXIT_CRITICAL(&s_generation_lock);
    return busy;
}

static void detail_task(void *argument);

static bool detail_launch(detail_job_t *job)
{
    taskENTER_CRITICAL(&s_generation_lock);
    s_worker_busy = true;
    taskEXIT_CRITICAL(&s_generation_lock);

    if (xTaskCreatePinnedToCore(detail_task, "file_detail", 8192, job, 4, NULL, 0) == pdPASS)
        return true;

    taskENTER_CRITICAL(&s_generation_lock);
    s_worker_busy = false;
    taskEXIT_CRITICAL(&s_generation_lock);
    return false;
}

static void stop_poll(void)
{
    if (s_poll_timer) {
        lv_timer_delete(s_poll_timer);
        s_poll_timer = NULL;
    }
}

void file_detail_loader_cancel(void)
{
    stop_poll();
    free_job(s_waiting);
    s_waiting = NULL;
    taskENTER_CRITICAL(&s_generation_lock);
    if (++s_generation == 0) s_generation = 1;
    detail_job_t *job = s_completed;
    s_completed = NULL;
    taskEXIT_CRITICAL(&s_generation_lock);
    free_job(job);
}

static void detail_poll(lv_timer_t *timer)
{
    if (timer != s_poll_timer) return;
    if (s_poll_profile != moonraker_config_generation()) {
        file_detail_loader_cancel();
        return;
    }

    taskENTER_CRITICAL(&s_generation_lock);
    detail_job_t *job = s_completed;
    s_completed = NULL;
    taskEXIT_CRITICAL(&s_generation_lock);
    if (!job && s_waiting && !worker_busy()) {
        job = s_waiting;
        s_waiting = NULL;
        if (detail_launch(job)) return;
        snprintf(job->metadata, sizeof(job->metadata), "Unable to start the metadata worker.");
    }
    if (!job) return;

    /* Retire polling before invoking UI code: the callback may reopen Files. */
    stop_poll();
    if (generation_current(job->generation) &&
        job->profile_generation == moonraker_config_generation()) {
        job->ready_cb(job->file, job->ok, job->metadata, job->thumbnail, job->revision);
    }
    free_job(job);
}

static void detail_task(void *argument)
{
    detail_job_t *job = (detail_job_t *)argument;
    snprintf(job->metadata, sizeof(job->metadata), "Metadata unavailable.");
    char *body = NULL;
    if (generation_current(job->generation) &&
        job->profile_generation == moonraker_config_generation()) {
        body = heap_caps_calloc(1, DETAIL_METADATA_BODY_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!body) body = heap_caps_calloc(1, DETAIL_METADATA_BODY_SIZE, MALLOC_CAP_8BIT);
    }

    if (body) {
        char encoded[PRINTER_FILES_MAX_PATH * 3];
        thumbnail_manager_url_encode(job->file, encoded, sizeof(encoded));
        int http_code = 0;
        esp_err_t error = ESP_FAIL;

        /* Visible-row downloads and reconnects can briefly deny a shared
         * request. Recover in this worker while the same popup is open.
         */
        for (unsigned attempt = 0; attempt < 3 && (generation_current(job->generation) && job->profile_generation==moonraker_config_generation()); ++attempt) {
            memset(body, 0, DETAIL_METADATA_BODY_SIZE);
            job->thumbnail[0] = '\0';
            if (moonraker_fetch_file_metadata(
                    job->host, job->port, job->api_key, encoded,
                    body, DETAIL_METADATA_BODY_SIZE, &http_code, &error)) {
                job->ok = printer_files_build_metadata_text(
                    job->file, body, job->thumbnail, sizeof(job->thumbnail),
                    job->metadata, sizeof(job->metadata), &job->revision);
                if (job->ok) break;
                snprintf(job->metadata, sizeof(job->metadata),
                         "Unable to read the file metadata response.");
            } else {
                snprintf(job->metadata, sizeof(job->metadata),
                         "Metadata request failed.\nHTTP %d\n%s",
                         http_code, esp_err_to_name(error));
                if (http_code == 401 || http_code == 403) break;
            }
            if (attempt + 1 < 3 && (generation_current(job->generation) && job->profile_generation==moonraker_config_generation())) {
                vTaskDelay(pdMS_TO_TICKS(500));
            }
        }
    }

    if (body) heap_caps_free(body);

    /* Hand this result to LVGL without waiting on the display lock. Only
     * the current request can fill the single slot. */
    const bool profile_current = job->profile_generation == moonraker_config_generation();
    taskENTER_CRITICAL(&s_generation_lock);
    if (profile_current && job->generation == s_generation && !s_completed) {
        s_completed = job;
        job = NULL;
    }
    s_worker_busy = false;
    taskEXIT_CRITICAL(&s_generation_lock);
    free_job(job);
    vTaskDelete(NULL);
}

bool file_detail_loader_start(
    const char *host,
    int port,
    const char *api_key,
    const char *file,
    file_detail_loader_ready_cb_t ready_cb)
{
    if (!host || !host[0] || strlen(host) >= MOONRAKER_CONFIG_HOST_LENGTH ||
        port <= 0 || port >= 65536 || !file || !file[0] ||
        strlen(file) >= PRINTER_FILES_MAX_PATH ||
        (api_key && strlen(api_key) >= MOONRAKER_CONFIG_API_KEY_LENGTH) || !ready_cb) {
        return false;
    }

    file_detail_loader_cancel();
    detail_job_t *job = heap_caps_calloc(
        1, sizeof(*job), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!job) {
        job = heap_caps_calloc(1, sizeof(*job), MALLOC_CAP_8BIT);
    }
    if (!job) return false;

    strlcpy(job->host, host, sizeof(job->host));
    strlcpy(job->api_key, api_key ? api_key : "", sizeof(job->api_key));
    strlcpy(job->file, file, sizeof(job->file));
    job->port = port;
    job->ready_cb = ready_cb;
    job->generation = s_generation;
    job->profile_generation = moonraker_config_generation();

    s_poll_profile = job->profile_generation;
    s_poll_timer = lv_timer_create(detail_poll, 50, NULL);
    if (!s_poll_timer) {
        free_job(job);
        return false;
    }

    if (worker_busy()) {
        s_waiting = job;
    } else if (!detail_launch(job)) {
        stop_poll();
        free_job(job);
        return false;
    }
    return true;
}
