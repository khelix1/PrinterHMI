#ifdef PRINTERHMI_DEMO_RUNTIME
#include "demo_mode.h"
#include "demo_ota.h"
#endif
#include "ota_manager.h"
#include "ota_release_catalog.h"

#include "ui_ota_popup.h"
#include "operator_event_log.h"
#include "network_activity_controller.h"

#include "esp_err.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *TAG = "ota_manager";

/* The worker publishes a bounded snapshot. Formatting and LVGL updates stay
 * on the UI thread; 64-bit clocks and strings cannot tear across the cores. */
typedef struct {
    int percent;
    int bytes;
    int total;
    char text[160];
    int64_t started_us;
    int64_t download_us;
    int64_t ended_us;
    bool downloading;
    bool ended;
} ota_progress_snapshot_t;
static ota_progress_snapshot_t s_progress;
static portMUX_TYPE s_progress_lock = portMUX_INITIALIZER_UNLOCKED;

static ota_progress_snapshot_t progress_snapshot(void)
{
    ota_progress_snapshot_t snapshot;
    portENTER_CRITICAL(&s_progress_lock);
    snapshot = s_progress;
    portEXIT_CRITICAL(&s_progress_lock);
    return snapshot;
}

static _Atomic bool s_task_running = false;
static _Atomic bool s_cancel_requested = false;
static _Atomic bool s_cancel_allowed = false;
static _Atomic bool s_cancel_complete = false;
static char s_task_url[192] = "";


#ifndef OTA_TEST_URL
#define OTA_TEST_URL ""
#endif

#define OTA_NVS_NAMESPACE "ota"
#define OTA_NVS_KEY_URL   "url"

static char s_ota_url[192] = "";
static bool s_ota_url_loaded = false;

static void ota_manager_load_url(void)
{
    if (s_ota_url_loaded) {
        return;
    }

    nvs_handle_t handle;
    size_t length = sizeof(s_ota_url);

    esp_err_t err = nvs_open(
        OTA_NVS_NAMESPACE,
        NVS_READONLY,
        &handle
    );

    if (err == ESP_OK) {
        err = nvs_get_str(
            handle,
            OTA_NVS_KEY_URL,
            s_ota_url,
            &length
        );

        nvs_close(handle);

        if (err == ESP_OK && s_ota_url[0] != '\0') {
            s_ota_url_loaded = true;
            return;
        }
    }

    /* A temporary storage failure only falls back for this visit. */
    s_ota_url_loaded = err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND;
    snprintf(
        s_ota_url,
        sizeof(s_ota_url),
        "%s",
        OTA_TEST_URL
    );
}

const char *ota_manager_get_url(void)
{
    ota_manager_load_url();
    return s_ota_url;
}

size_t ota_manager_url_capacity(void)
{
    return sizeof(s_ota_url);
}

void ota_manager_set_url(const char *url)
{
    if (!url || !url[0]) return;
    size_t length = strnlen(url, sizeof(s_ota_url));
    if (length >= sizeof(s_ota_url)) return;
    if (s_ota_url_loaded && !strcmp(s_ota_url, url)) return;

    /* Capture aliased input before storage calls. Only committed values may
     * replace the remembered URL displayed on the next visit. */
    char candidate[sizeof(s_ota_url)];
    memcpy(candidate, url, length + 1);
    nvs_handle_t handle;
    esp_err_t err = nvs_open(OTA_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "OTA: failed to open NVS for URL save: %s", esp_err_to_name(err));
        return;
    }
    err = nvs_set_str(handle, OTA_NVS_KEY_URL, candidate);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err == ESP_OK) {
        memcpy(s_ota_url, candidate, length + 1);
        s_ota_url_loaded = true;
        ESP_LOGI(TAG, "OTA: saved URL to NVS");
    } else {
        ESP_LOGW(TAG, "OTA: failed to save URL: %s", esp_err_to_name(err));
    }
}

static void set_state(const char *text, int percent)
{
    char message[sizeof(s_progress.text)] = "";
    if (text) snprintf(message, sizeof(message), "%s", text);
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    portENTER_CRITICAL(&s_progress_lock);
    if (text) memcpy(s_progress.text, message, sizeof(message));
    s_progress.percent = percent;
    portEXIT_CRITICAL(&s_progress_lock);
}

static void transfer_end(void)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_progress_lock);
    if (!s_progress.ended) {
        s_progress.ended = true;
        s_progress.ended_us = now;
    }
    portEXIT_CRITICAL(&s_progress_lock);
}

static void transfer_record(esp_https_ota_handle_t handle)
{
    /* SDK image counters exclude HTTP redirect bodies and headers. */
    int bytes = esp_https_ota_get_image_len_read(handle);
    int total = esp_https_ota_get_image_size(handle);
    portENTER_CRITICAL(&s_progress_lock);
    if (bytes >= 0) s_progress.bytes = bytes;
    if (total > 0) s_progress.total = total;
    if (!s_cancel_requested) {
        s_progress.percent = s_progress.total > 0
            ? (int)((int64_t)s_progress.bytes * 100 / s_progress.total) : -1;
        if (s_progress.percent > 99) s_progress.percent = 99;
        memcpy(s_progress.text, "Downloading firmware...", sizeof("Downloading firmware..."));
    }
    portEXIT_CRITICAL(&s_progress_lock);
}

static void transfer_format(const ota_progress_snapshot_t *snapshot,
                            int64_t now, char *out, size_t capacity)
{
    int64_t end = snapshot->ended ? snapshot->ended_us : now;
    int64_t elapsed = end > snapshot->started_us ? end - snapshot->started_us : 0;
    int64_t download = snapshot->downloading && end > snapshot->download_us
        ? end - snapshot->download_us : 0;
    if (download > 0 && snapshot->bytes > 0) {
        unsigned long long tenths =
            (unsigned long long)snapshot->bytes * 10000000ULL /
            (unsigned long long)download / 1024ULL;
        snprintf(out, capacity, "Average: %llu.%llu KiB/s | Elapsed: %lld s",
                 tenths / 10, tenths % 10, (long long)(elapsed / 1000000));
    } else {
        snprintf(out, capacity, "Average: -- | Elapsed: %lld s",
                 (long long)(elapsed / 1000000));
    }
}

/* Captured and used only by update_task, including all cleanup. UI cancellation
 * publishes a flag; it never closes a live SDK client on another core. */
static esp_http_client_handle_t s_worker_http;
static esp_err_t ota_http_init(esp_http_client_handle_t client)
{
    s_worker_http = client;
    return ESP_OK;
}

static void update_task(void *arg)
{
    (void)arg;

    ESP_LOGI(TAG,
             "task starting");


    operator_event_log_add(
        OPERATOR_EVENT_INFO,
        "Firmware update started");

    s_worker_http = NULL;
    esp_https_ota_handle_t ota_handle = NULL;
    esp_err_t result = ESP_FAIL;
    bool network_owned = false;
    const char *failure_message = "Network is busy. Wait for other operations to finish and retry.";

    set_state("Preparing Network...", 5);


    /* The release browser loads GitHub metadata asynchronously. Do not claim
     * the OTA exclusive lane while that task is still using the shared lane;
     * otherwise the catalog sees the exclusive bit and both operations race. */
    for (int elapsed_ms = 0; ; elapsed_ms += 50) {
        if (s_cancel_requested) {
            goto cancelled;
        }

        ota_release_catalog_snapshot_t catalog_snapshot;
        ota_release_catalog_snapshot(&catalog_snapshot);
        if (catalog_snapshot.state != OTA_RELEASE_CATALOG_LOADING) {
            break;
        }

        if (elapsed_ms >= 20000) {
            failure_message = "Release list is still loading. Wait for it to finish and retry.";
            result = ESP_ERR_TIMEOUT;
            goto failed;
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }

    /* Queue behind a catalog, thumbnail, scan, or switch instead of failing
     * OTA from the LVGL callback when another exclusive owner is finishing.
     */
    for (int elapsed_ms = 0;
         elapsed_ms < 20000 && !network_owned;
         elapsed_ms += 50) {
        if (s_cancel_requested) {
            goto cancelled;
        }

        network_owned =
            network_activity_controller_request_exclusive();

        if (!network_owned) {
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }

    if (!network_owned) {
        result = ESP_ERR_TIMEOUT;
        goto failed;
    }

    for (int elapsed_ms = 0; elapsed_ms < 20000; elapsed_ms += 50) {
        if (s_cancel_requested) {
            goto cancelled;
        }

        if (network_activity_controller_exclusive_ready()) {
            break;
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }

    if (!network_activity_controller_exclusive_ready()) {
        result = ESP_ERR_TIMEOUT;
        goto failed;
    }

    failure_message = "Could not open the firmware download. Check the URL and Wi-Fi connection.";

    set_state("Checking Server...", 10);

    esp_http_client_config_t http_config = {
        .url = s_task_url,
        .timeout_ms = 15000,
        .keep_alive_enable = true,
        /* Larger reads reduce HTTP/flash loop overhead. Keep bounded memory. */
        .buffer_size = 4096,
        .crt_bundle_attach = esp_crt_bundle_attach,

        /*
         * GitHub redirects browser_download_url to a signed asset URL whose
         * request target is longer than ESP HTTP client's 512-byte default.
         * This is the request/header buffer, not a firmware download buffer.
         */
        .buffer_size_tx = 2048,
    };

    esp_https_ota_config_t ota_config = {
        .http_config = &http_config,
        .http_client_init_cb = ota_http_init,
    };

    result = esp_https_ota_begin(&ota_config, &ota_handle);

    if (result != ESP_OK) {
        if (s_cancel_requested) {
            goto cancelled;
        }
        goto failed;
    }

    int64_t download_started = esp_timer_get_time();
    portENTER_CRITICAL(&s_progress_lock);
    s_progress.download_us = download_started;
    s_progress.downloading = true;
    portEXIT_CRITICAL(&s_progress_lock);

    failure_message = "Firmware download failed. Check the connection and firmware file.";
    bool short_reads = false;
    int last_bytes = 0;
    int64_t last_data_us = download_started;
    while (true) {
        if (s_cancel_requested) {
            goto cancelled;
        }

        result = esp_https_ota_perform(ota_handle);
        transfer_record(ota_handle);

        /* The first perform reads/verifies the image header internally. Keep
         * the connection/header timeout there; subsequent body reads yield
         * after one second so a stalled server cannot delay Cancel by 15s.
         * IDF returns IN_PROGRESS on read EAGAIN. Allow 15s without image
         * progress overall, rather than failing a healthy slow connection. */
        int bytes = esp_https_ota_get_image_len_read(ota_handle);
        int64_t now = esp_timer_get_time();
        if (bytes > last_bytes) {
            last_bytes = bytes;
            last_data_us = now;
        }
        if (!short_reads && result == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
            result = esp_http_client_set_timeout_ms(s_worker_http, 1000);
            if (result != ESP_OK) goto failed;
            short_reads = true;
            result = ESP_ERR_HTTPS_OTA_IN_PROGRESS;
        }
        if (s_cancel_requested) goto cancelled;
        if (result == ESP_ERR_HTTPS_OTA_IN_PROGRESS &&
            now - last_data_us >= 15000000) {
            failure_message = "Firmware download stalled. Check the connection and retry.";
            result = ESP_ERR_TIMEOUT;
            goto failed;
        }

        if (result == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
            continue;
        }

        break;
    }

    if (s_cancel_requested) {
        goto cancelled;
    }

    if (result != ESP_OK) {
        goto failed;
    }

    if (!esp_https_ota_is_complete_data_received(ota_handle)) {
        failure_message = "Firmware download is incomplete. Check the file and retry.";
        result = ESP_FAIL;
        goto failed;
    }

    /*
     * Cancellation ends here. Once finish begins it may validate the image
     * and switch the boot partition, so the UI must no longer offer CANCEL.
     */
    portENTER_CRITICAL(&s_progress_lock);
    bool cancelled_before_finish = s_cancel_requested;
    s_cancel_allowed = false;
    portEXIT_CRITICAL(&s_progress_lock);
    if (cancelled_before_finish) goto cancelled;
    transfer_end();
    set_state("Validating Firmware...", 99);

    failure_message = "Firmware installation failed. Check that the image is valid for this panel.";
    result = esp_https_ota_finish(ota_handle);
    ota_handle = NULL;
    s_worker_http = NULL;

    if (result == ESP_OK) {
        set_state("Update Complete\nRebooting...", 100);

        ESP_LOGI(TAG, "success, rebooting");
        operator_event_log_add(
            OPERATOR_EVENT_INFO,
            "Firmware update completed; rebooting");

        esp_restart();
    }

failed:
    portENTER_CRITICAL(&s_progress_lock);
    bool cancelled_before_failure = s_cancel_requested;
    s_cancel_allowed = false;
    portEXIT_CRITICAL(&s_progress_lock);
    if (cancelled_before_failure) goto cancelled;
    s_worker_http = NULL;
    transfer_end();

    if (ota_handle) {
        esp_err_t abort_result =
            esp_https_ota_abort(ota_handle);

        if (abort_result != ESP_OK) {
            ESP_LOGW(TAG,
                     "OTA abort after failure returned: %s",
                     esp_err_to_name(abort_result));
        }

        ota_handle = NULL;
    }

    set_state(failure_message, 0);

    ESP_LOGE(TAG,
             "failed: %s",
             esp_err_to_name(result));

    operator_event_log_add(
        OPERATOR_EVENT_ERROR,
        "Firmware update failed: %s",
        esp_err_to_name(result));

    if (network_owned) {
        network_activity_controller_release_exclusive();
    }
    portENTER_CRITICAL(&s_progress_lock);
    s_task_running = false;
    portEXIT_CRITICAL(&s_progress_lock);
    vTaskDelete(NULL);
    return;

cancelled:
    portENTER_CRITICAL(&s_progress_lock);
    s_cancel_allowed = false;
    portEXIT_CRITICAL(&s_progress_lock);
    s_worker_http = NULL;
    transfer_end();

    if (ota_handle) {
        esp_err_t abort_result =
            esp_https_ota_abort(ota_handle);

        if (abort_result != ESP_OK) {
            ESP_LOGW(TAG,
                     "OTA cancel abort returned: %s",
                     esp_err_to_name(abort_result));
        }

        ota_handle = NULL;
    }

    set_state("Update Cancelled", 0);

    ESP_LOGI(TAG, "OTA cancelled safely");
    operator_event_log_add(
        OPERATOR_EVENT_WARNING,
        "Firmware update cancelled safely");

    if (network_owned) {
        network_activity_controller_release_exclusive();
    }
    portENTER_CRITICAL(&s_progress_lock);
    s_cancel_complete = true;
    s_task_running = false;
    portEXIT_CRITICAL(&s_progress_lock);
    vTaskDelete(NULL);
}

bool ota_manager_start(const char *url)
{
#ifdef PRINTERHMI_DEMO_RUNTIME
    if (demo_mode_enabled()) return false;
#endif
    if (!url || !url[0] || strnlen(url, sizeof(s_task_url)) >= sizeof(s_task_url)) {
        return false;
    }

    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_progress_lock);
    if (s_task_running || s_cancel_complete) {
        portEXIT_CRITICAL(&s_progress_lock);
        return false;
    }
    s_task_running = true;
    s_cancel_requested = false;
    s_cancel_allowed = true;
    memset(&s_progress, 0, sizeof(s_progress));
    s_progress.started_us = now;
    s_progress.percent = 5;
    memcpy(s_progress.text, "Starting OTA...", sizeof("Starting OTA..."));
    portEXIT_CRITICAL(&s_progress_lock);

    snprintf(s_task_url, sizeof(s_task_url), "%s", url);

    ESP_LOGI(TAG,
             "starting firmware update task");

    BaseType_t result = xTaskCreate(
        update_task,
        "ota_update",
        12288,
        NULL,
        5,
        NULL);

    if (result != pdPASS) {
        portENTER_CRITICAL(&s_progress_lock);
        s_cancel_allowed = false;
        portEXIT_CRITICAL(&s_progress_lock);
        transfer_end();
        set_state("Unable to start OTA task.", 0);
        portENTER_CRITICAL(&s_progress_lock);
        s_task_running = false;
        portEXIT_CRITICAL(&s_progress_lock);
        ESP_LOGE(TAG, "failed to create OTA task");
        operator_event_log_add(
            OPERATOR_EVENT_ERROR,
            "Unable to start firmware-update task");
        return false;
    }

    ui_ota_progress_show(ota_manager_cancel);
    return true;
}

bool ota_manager_is_running(void)
{
#ifdef PRINTERHMI_DEMO_RUNTIME
    if (demo_mode_enabled()) return demo_ota_running();
#endif
    return s_task_running;
}

void ota_manager_cancel(void)
{
#ifdef PRINTERHMI_DEMO_RUNTIME
    if (demo_mode_enabled()) return;
#endif
    portENTER_CRITICAL(&s_progress_lock);
    if (!s_task_running || !s_cancel_allowed || s_cancel_requested) {
        portEXIT_CRITICAL(&s_progress_lock);
        return;
    }
    s_cancel_requested = true;
    memcpy(s_progress.text, "Cancelling OTA...", sizeof("Cancelling OTA..."));
    portEXIT_CRITICAL(&s_progress_lock);

    ESP_LOGI(TAG, "OTA cancellation requested");
}

void ota_manager_pump_ui(void)
{
#ifdef PRINTERHMI_DEMO_RUNTIME
    if (demo_mode_enabled()) return;
#endif
    if (s_cancel_complete) {
        ui_ota_progress_close();
        portENTER_CRITICAL(&s_progress_lock);
        s_cancel_complete = false;
        portEXIT_CRITICAL(&s_progress_lock);
        return;
    }

    ota_progress_snapshot_t snapshot = progress_snapshot();
    ui_ota_progress_pump(snapshot.text, snapshot.percent,
                         snapshot.bytes, snapshot.total, s_cancel_allowed);
    char transfer[112];
    transfer_format(&snapshot, esp_timer_get_time(), transfer, sizeof(transfer));
    ui_ota_progress_set_transfer(transfer);
}
