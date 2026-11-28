#include "file_print_start.h"

#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#include "moonraker_config_controller.h"
#include "printer_connection_policy.h"
#include "printer_files.h"

typedef struct {
    char host[MOONRAKER_CONFIG_HOST_LENGTH];
    char api_key[MOONRAKER_CONFIG_API_KEY_LENGTH];
    char file[PRINTER_FILES_MAX_PATH];
    int port;
    uint32_t request, generation, job;
    file_print_start_done_cb_t done;
    bool started, uncertain;
    char message[128];
} print_start_request_t;

static lv_timer_t *s_timer;
static portMUX_TYPE s_result_lock = portMUX_INITIALIZER_UNLOCKED;
static print_start_request_t *s_result;

static void clear_key(print_start_request_t *request)
{
    volatile char *key = request->api_key;
    for (size_t i = 0; i < sizeof(request->api_key); ++i) key[i] = 0;
}

static bool can_submit(void *context)
{
    print_start_request_t *request = context;
    moonraker_state_t state;
    moonraker_state_snapshot(&state);
    if (request->generation == moonraker_config_generation() &&
        request->job == state.print_job_revision && !printer_idle_reason(&state)[0])
        return true;

    snprintf(request->message, sizeof(request->message),
             "Printer state changed before sending. Review the file again.");
    return false;
}

static void start_task(void *argument)
{
    print_start_request_t *request = argument;
    if (can_submit(request)) {
        int code = 0;
        esp_err_t error = ESP_FAIL;
        ESP_LOGI("file_print_start", "START_PRINT_API filename=%s", request->file);
        request->started = moonraker_start_print_file(
            request->host, request->port, request->api_key, request->file,
            &code, &error, &request->uncertain, can_submit, request);
        if (!request->started && !request->message[0]) {
            if (code > 0)
                snprintf(request->message, sizeof(request->message), "Start print failed (HTTP %d).", code);
            else
                snprintf(request->message, sizeof(request->message), "Start print failed: %s.", esp_err_to_name(error));
        }
    }
    clear_key(request);
    taskENTER_CRITICAL(&s_result_lock);
    s_result = request;
    taskEXIT_CRITICAL(&s_result_lock);
    vTaskDelete(NULL);
}

static void deliver_result(lv_timer_t *timer)
{
    taskENTER_CRITICAL(&s_result_lock);
    print_start_request_t *result = s_result;
    s_result = NULL;
    taskEXIT_CRITICAL(&s_result_lock);
    if (!result) return;

    s_timer = NULL;
    lv_timer_delete(timer);
    result->done(result->request, result->started, result->uncertain, result->message);
    heap_caps_free(result);
}

bool file_print_start_queue(const char *file, uint32_t request, uint32_t generation,
                            uint32_t job, file_print_start_done_cb_t done)
{
    if (s_timer || !file || !file[0] || strlen(file) >= PRINTER_FILES_MAX_PATH ||
        !request || !done || generation != moonraker_config_generation())
        return false;

    print_start_request_t *work = heap_caps_calloc(1, sizeof(*work), MALLOC_CAP_8BIT);
    if (!work) return false;

    strlcpy(work->host, moonraker_config_host(), sizeof(work->host));
    strlcpy(work->api_key, moonraker_config_api_key(), sizeof(work->api_key));
    strlcpy(work->file, file, sizeof(work->file));
    work->port = moonraker_config_port();
    work->request = request;
    work->generation = generation;
    work->job = job;
    work->done = done;

    s_timer = lv_timer_create(deliver_result, 50, NULL);
    if (s_timer && xTaskCreatePinnedToCore(start_task, "print_start", 8192, work, 4, NULL, 0) == pdPASS)
        return true;

    if (s_timer) lv_timer_delete(s_timer);
    s_timer = NULL;
    clear_key(work);
    heap_caps_free(work);
    return false;
}
