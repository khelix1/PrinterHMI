#include "endstop_status_controller.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "cJSON.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

static endstop_status_snapshot_t s_status;
static uint32_t s_request = ENDSTOP_REQUEST_FIRST;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

static void fail_locked(int64_t now, const char *message)
{
    s_status.updated_us = now;
    s_status.waiting = false;
    if (!message || !message[0]) message = "Endstop query failed. Retrying...";
    snprintf(s_status.error, sizeof(s_status.error), "%s", message);
}

static void expire_locked(int64_t now)
{
    if (s_status.waiting && now - s_status.updated_us >= ENDSTOP_QUERY_TIMEOUT_US)
        fail_locked(now, "Endstop query timed out. Retrying...");
}

void endstop_status_controller_reset(void)
{
    portENTER_CRITICAL(&s_lock);
    memset(&s_status, 0, sizeof(s_status));
    portEXIT_CRITICAL(&s_lock);
}

uint32_t endstop_status_controller_begin(uint32_t generation)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_lock);
    if (++s_request >= 0x80000000U) s_request = ENDSTOP_REQUEST_FIRST;
    if (s_status.owner_generation != generation) memset(&s_status, 0, sizeof(s_status));
    s_status.waiting = true;
    s_status.error[0] = '\0';
    s_status.owner_generation = generation;
    s_status.request_id = s_request;
    s_status.updated_us = now;
    uint32_t id = s_request;
    portEXIT_CRITICAL(&s_lock);
    return id;
}

void endstop_status_controller_failed(uint32_t id, uint32_t generation, const char *message)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_lock);
    if (s_status.waiting && s_status.request_id == id && s_status.owner_generation == generation)
        fail_locked(now, message);
    portEXIT_CRITICAL(&s_lock);
}

bool endstop_status_controller_merge(const struct cJSON *root, uint32_t generation)
{
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(root, "id");
    if (!cJSON_IsNumber(id) || !isfinite(id->valuedouble) ||
        floor(id->valuedouble) != id->valuedouble ||
        id->valuedouble < ENDSTOP_REQUEST_FIRST ||
        id->valuedouble >= 0x80000000U) return false;
    endstop_status_snapshot_t next = {0};
    next.owner_generation = generation;
    next.request_id = (uint32_t)id->valuedouble;
    next.updated_us = esp_timer_get_time();
    const cJSON *result = cJSON_GetObjectItemCaseSensitive(root, "result");
    const cJSON *error = cJSON_GetObjectItemCaseSensitive(root, "error");
    if (!cJSON_IsObject(result) || error) {
        const cJSON *message = cJSON_GetObjectItemCaseSensitive(error, "message");
        if (cJSON_IsString(message)) {
            const char *detail = message->valuestring + strspn(message->valuestring, " \r\n\t");
            snprintf(next.error, sizeof(next.error), "%s", detail);
        }
    } else {
        const cJSON *entry;
        bool invalid = false;
        cJSON_ArrayForEach(entry, result) {
            if (!entry->string || !entry->string[0] || strlen(entry->string) >= ENDSTOP_STATUS_NAME_MAX ||
                strpbrk(entry->string, "\r\n\t") || !cJSON_IsString(entry) ||
                (strcmp(entry->valuestring, "open") && strcmp(entry->valuestring, "TRIGGERED"))) {
                invalid = true;
                continue;
            }
            bool triggered = !strcmp(entry->valuestring, "TRIGGERED");
            size_t index = 0;
            while (index < next.count && strcmp(next.items[index].name, entry->string)) ++index;
            if (index < next.count) {
                if (next.items[index].triggered != triggered) {
                    snprintf(next.error, sizeof(next.error), "Conflicting readings for %s. Retrying...", entry->string);
                    break;
                }
                continue;
            }
            if (next.count == ENDSTOP_STATUS_MAX) { next.truncated = true; continue; }
            snprintf(next.items[index].name, ENDSTOP_STATUS_NAME_MAX, "%s", entry->string);
            next.items[index].triggered = triggered;
            ++next.count;
        }
        if (invalid && !next.count)
            snprintf(next.error, sizeof(next.error), "No valid endstop readings in the reply. Retrying...");
        next.truncated |= invalid;
        next.valid = !next.error[0];
    }
    portENTER_CRITICAL(&s_lock);
    if (s_status.waiting && s_status.request_id == next.request_id &&
        s_status.owner_generation == generation) {
        expire_locked(next.updated_us);
        if (s_status.waiting) {
            if (next.valid) s_status = next;
            else fail_locked(next.updated_us, next.error);
        }
    }
    portEXIT_CRITICAL(&s_lock);
    return true; /* Consume even a late response from a closed viewer. */
}

void endstop_status_controller_snapshot(endstop_status_snapshot_t *out)
{
    if (!out) return;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_lock);
    expire_locked(now);
    *out = s_status;
    portEXIT_CRITICAL(&s_lock);
}
