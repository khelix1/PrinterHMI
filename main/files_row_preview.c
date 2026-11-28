#include "files_row_preview.h"
#include "files_row_rgb_cache.h"
#include "moonraker_config_controller.h"
#include "files_preview_identity.h"

#include <stdint.h>
#include <math.h>
#include "moonraker_file_metadata.h"
#include <stdio.h>
#include <string.h>

#include "bsp/esp-bsp.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "moonraker.h"
#include "thumbnail_manager.h"
#include "thumbnail_render.h"
#include "misc/cache/instance/lv_image_cache.h"

#define TAG "files_row_preview"
/* Row wells are at most 76 px. The lightbox loads its own original on tap. */
#define ROW_PREVIEW_WIDTH 96
#define ROW_PREVIEW_HEIGHT 96
/* Match the Files browser's 64-entry bound; avoid silently losing requests
 * after scrolling beyond 24 slots or overflowing a twelve-job queue. */
#define ROW_PREVIEW_SLOT_COUNT 64
#define ROW_PREVIEW_QUEUE_LENGTH ROW_PREVIEW_SLOT_COUNT
#define ROW_PREVIEW_PUBLISH_BATCH 4

typedef enum {
    ROW_PREVIEW_EMPTY = 0,
    ROW_PREVIEW_IDLE,
    ROW_PREVIEW_QUEUED,
    ROW_PREVIEW_LOADING,
    ROW_PREVIEW_RENDERED,
    ROW_PREVIEW_READY,
    ROW_PREVIEW_FAILED,
} row_preview_state_t;

typedef struct {
    char file[PRINTER_FILES_MAX_PATH];
    uint16_t *pixels;
    lv_image_dsc_t image;
    uint16_t width, height;
    uint32_t generation;
    uint64_t revision;
    row_preview_state_t state;
} row_preview_slot_t;

typedef struct {
    int slot;
    uint32_t generation;
} row_preview_job_t;

static row_preview_slot_t *s_slots;
static QueueHandle_t s_queue;
static SemaphoreHandle_t s_lock;
static bool s_worker_started;
static lv_timer_t *s_publish_timer;
static uint32_t s_generation,s_profile_generation;
static char s_host[MOONRAKER_CONFIG_HOST_LENGTH];
static char s_api_key[MOONRAKER_CONFIG_API_KEY_LENGTH];
static int s_port;
static bool s_sd_available;
static files_row_preview_ready_cb_t s_ready_cb;

static bool ensure_runtime(void)
{
    if (!s_slots) {
        s_slots = heap_caps_calloc(
            ROW_PREVIEW_SLOT_COUNT,
            sizeof(*s_slots),
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

        if (!s_slots) {
            s_slots = heap_caps_calloc(
                ROW_PREVIEW_SLOT_COUNT,
                sizeof(*s_slots),
                MALLOC_CAP_8BIT);
        }
    }

    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
    }

    if (!s_queue) {
        s_queue = xQueueCreate(
            ROW_PREVIEW_QUEUE_LENGTH,
            sizeof(row_preview_job_t));
    }

    return s_slots && s_lock && s_queue;
}

static bool preview_job_current_locked(const row_preview_job_t *job, const char *file)
{
    return job->slot >= 0 && job->slot < ROW_PREVIEW_SLOT_COUNT &&
        job->generation == s_generation && s_slots[job->slot].generation == job->generation &&
        s_slots[job->slot].state == ROW_PREVIEW_LOADING &&
        !strcmp(s_slots[job->slot].file, file) &&
        s_profile_generation == moonraker_config_generation();
}

static bool preview_job_current(const row_preview_job_t *job, const char *file)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool current = preview_job_current_locked(job, file);
    xSemaphoreGive(s_lock);
    return current;
}

static bool fetch_preview_png(
    const row_preview_job_t *job,
    const char *host,
    int port,
    const char *api_key,
    const char *file,
    uint8_t **png_out,
    size_t *png_size_out)
{
    *png_out = NULL;
    *png_size_out = 0;

    char *metadata = heap_caps_calloc(
        1,
        MOONRAKER_METADATA_CAPACITY,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (!metadata) {
        metadata = heap_caps_calloc(
            1,
            MOONRAKER_METADATA_CAPACITY,
            MALLOC_CAP_8BIT);
    }

    if (!metadata) return false;

    char encoded_file[512];
    thumbnail_manager_url_encode(
        file,
        encoded_file,
        sizeof(encoded_file));

    int http_code = 0;
    esp_err_t error = ESP_FAIL;
    bool metadata_ok = moonraker_fetch_file_metadata(
        host,
        port,
        api_key,
        encoded_file,
        metadata,
        MOONRAKER_METADATA_CAPACITY,
        &http_code,
        &error);

    char thumbnail_path[192] = "";
    bool has_thumbnail = metadata_ok && preview_job_current(job, file) &&
        moonraker_metadata_thumbnail_path(
            metadata, file, ROW_PREVIEW_WIDTH,
            thumbnail_path,
            sizeof(thumbnail_path));

    heap_caps_free(metadata);

    if (!has_thumbnail || !preview_job_current(job, file)) return false;

    char encoded_thumbnail[768];
    thumbnail_manager_url_encode(
        thumbnail_path,
        encoded_thumbnail,
        sizeof(encoded_thumbnail));

    if (!moonraker_fetch_thumbnail_encoded_with_api_key(
            host,
            port,
            api_key,
            encoded_thumbnail,
            png_out,
            png_size_out)) {
        return false;
    }

    return true;
}

/* Each slot owns at most one rendered buffer. The worker never binds images. */
static void stage_preview_result(const row_preview_job_t *job, const char *file,
    uint16_t **rendered, bool rendered_ok, int width, int height)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (preview_job_current_locked(job, file)) {
        row_preview_slot_t *slot = &s_slots[job->slot];
        slot->state = ROW_PREVIEW_FAILED;
        if (rendered_ok && *rendered && width > 0 && height > 0 &&
            width <= ROW_PREVIEW_WIDTH && height <= ROW_PREVIEW_HEIGHT) {
            slot->pixels = *rendered;
            *rendered = NULL;
            slot->width = width;
            slot->height = height;
            slot->state = ROW_PREVIEW_RENDERED;
        }
    }
    xSemaphoreGive(s_lock);
}

static void reset_slot_image(row_preview_slot_t *slot)
{
    if (slot->image.data) lv_image_cache_drop(&slot->image);
    memset(&slot->image, 0, sizeof(slot->image));
    heap_caps_free(slot->pixels);
    slot->pixels = NULL;
}

static void publish_previews(lv_timer_t *timer)
{
    bool pending = false;
    unsigned published = 0;
    uint32_t generation = s_generation;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int index = 0; index < ROW_PREVIEW_SLOT_COUNT; ++index) {
        if (s_profile_generation != moonraker_config_generation()) {
            xSemaphoreGive(s_lock);
            files_row_preview_suspend();
            return;
        }
        row_preview_slot_t *slot = &s_slots[index];
        const lv_image_dsc_t *image = NULL;
        char file[sizeof(slot->file)];
        files_row_preview_ready_cb_t ready = s_ready_cb;
        if (slot->state == ROW_PREVIEW_RENDERED && published < ROW_PREVIEW_PUBLISH_BATCH) {
            slot->image = (lv_image_dsc_t){
                .header = {
                    .magic = LV_IMAGE_HEADER_MAGIC,
                    .cf = LV_COLOR_FORMAT_RGB565,
                    .w = slot->width,
                    .h = slot->height,
                    .stride = slot->width * sizeof(uint16_t),
                },
                .data_size = (size_t)slot->width * slot->height * sizeof(uint16_t),
                .data = (const uint8_t *)slot->pixels,
            };
            slot->state = ROW_PREVIEW_READY;
            image = &slot->image;
            memcpy(file, slot->file, sizeof(file));
            ++published;
        }
        pending |= slot->state == ROW_PREVIEW_RENDERED ||
                   slot->state == ROW_PREVIEW_QUEUED || slot->state == ROW_PREVIEW_LOADING;

        if (image && ready) {
            xSemaphoreGive(s_lock);
            ready(file, image);
            /* Delivery can close the browser or start a new list generation. */
            if (generation != s_generation) return;
            xSemaphoreTake(s_lock, portMAX_DELAY);
        }
    }
    xSemaphoreGive(s_lock);
    if (!pending) lv_timer_pause(timer);
}

static void preview_worker(void *arg)
{
    (void)arg;
    row_preview_job_t job;

    while (true) {
        if (xQueueReceive(s_queue, &job, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        char host[sizeof(s_host)];
        char api_key[sizeof(s_api_key)];
        char file[PRINTER_FILES_MAX_PATH];
        int port = 0;
        bool sd_available = false;uint64_t revision=0;

        xSemaphoreTake(s_lock, portMAX_DELAY);

        bool current =
            job.slot >= 0 &&
            job.slot < ROW_PREVIEW_SLOT_COUNT &&
            job.generation == s_generation &&
            s_slots[job.slot].generation == job.generation &&
            s_slots[job.slot].state == ROW_PREVIEW_QUEUED;

        if (current) {
            s_slots[job.slot].state = ROW_PREVIEW_LOADING;
            strlcpy(host, s_host, sizeof(host));
            strlcpy(api_key, s_api_key, sizeof(api_key));
            strlcpy(file, s_slots[job.slot].file, sizeof(file));
            port = s_port;
            sd_available = s_sd_available;revision=s_slots[job.slot].revision;
        }

        xSemaphoreGive(s_lock);

        if (!current) continue;

        uint16_t *rendered=heap_caps_malloc(ROW_PREVIEW_WIDTH*ROW_PREVIEW_HEIGHT*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        bool rendered_ok=false;int width=0,height=0;
        if(rendered&&preview_job_current(&job,file)&&sd_available&&revision)
            rendered_ok=files_row_rgb_load(revision,rendered,ROW_PREVIEW_WIDTH*ROW_PREVIEW_HEIGHT,&width,&height);
        uint8_t *png=NULL;size_t png_size=0;
        bool fetched=!rendered_ok&&rendered&&preview_job_current(&job,file)&&
            fetch_preview_png(&job,host,port,api_key,file,&png,&png_size);
        if(fetched&&preview_job_current(&job,file)){
#if LV_USE_LODEPNG
            if (thumbnail_render_is_png(png, png_size)) {
                rendered_ok = thumbnail_render_png_rgb565_aspect(png, png_size,
                    rendered, ROW_PREVIEW_WIDTH, ROW_PREVIEW_HEIGHT, &width, &height);
            } else
#endif
            if (bsp_display_lock(2500)) {
                if (preview_job_current(&job, file)) {
                    lv_image_dsc_t raw = {
#if defined(LV_IMAGE_HEADER_MAGIC)
                        .header.magic = LV_IMAGE_HEADER_MAGIC,
#endif
                        .header.cf = LV_COLOR_FORMAT_RAW,
                        .data = png, .data_size = png_size,
                    };
                    rendered_ok = thumbnail_render_to_rgb565_aspect(&raw, rendered,
                        ROW_PREVIEW_WIDTH, ROW_PREVIEW_HEIGHT, &width, &height);
                }
                bsp_display_unlock();
            }
            if(rendered_ok&&sd_available&&revision&&preview_job_current(&job,file))
                (void)files_row_rgb_store(revision,rendered,width,height);
        }
        heap_caps_free(png);
        volatile char *key_bytes=api_key;for(size_t i=0;i<sizeof(api_key);i++)key_bytes[i]=0;

        stage_preview_result(&job, file, &rendered, rendered_ok, width, height);
        heap_caps_free(rendered);

    }
}

void files_row_preview_begin(
    const char *host,
    int port,
    const char *api_key,
    bool sd_available,
    const printer_file_entry_t *entries, size_t count,
    files_row_preview_ready_cb_t ready_cb)
{
    if (!ensure_runtime()) {
        ESP_LOGE(TAG, "Runtime allocation failed");
        return;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);

    if(!entries)count=0;
    if(count>ROW_PREVIEW_SLOT_COUNT)count=ROW_PREVIEW_SLOT_COUNT;
    uint32_t profile=moonraker_config_generation();
    bool same=profile==s_profile_generation&&port==s_port&&!strcmp(s_host,host?host:"")&&!strcmp(s_api_key,api_key?api_key:"");
    int profile_index = moonraker_config_active_profile_index();
    uint32_t scope = moonraker_config_preview_scope(profile_index);
    uint64_t revisions[ROW_PREVIEW_SLOT_COUNT];
    for(size_t i=0;i<count;i++)
        revisions[i]=files_preview_key(host,port,profile_index,scope,entries[i].path,
            (files_preview_revision_t){entries[i].size,entries[i].modified});
    s_generation++;if(!s_generation)s_generation=1;s_profile_generation=profile;
    strlcpy(s_host,host?host:"",sizeof(s_host));strlcpy(s_api_key,api_key?api_key:"",sizeof(s_api_key));
    s_port=port;s_sd_available=sd_available;s_ready_cb=ready_cb;
    for(int index=0;index<ROW_PREVIEW_SLOT_COUNT;index++){
        row_preview_slot_t *slot=&s_slots[index];bool keep=false;
        if(same&&slot->state==ROW_PREVIEW_READY&&slot->pixels&&slot->revision)
            for(size_t i=0;i<count;i++)if(revisions[i]==slot->revision&&!strcmp(entries[i].path,slot->file)){keep=true;break;}
        slot->generation=s_generation;
        if (!keep) {
            reset_slot_image(slot);
            slot->file[0] = '\0';
            slot->revision = 0;
            slot->state = ROW_PREVIEW_EMPTY;
        }
    }
    for(size_t i=0;i<count;i++){
        bool found=false;
        for(int index=0;index<ROW_PREVIEW_SLOT_COUNT;index++)if(s_slots[index].state!=ROW_PREVIEW_EMPTY&&!strcmp(s_slots[index].file,entries[i].path)){found=true;break;}
        if(found)continue;
        for(int index=0;index<ROW_PREVIEW_SLOT_COUNT;index++)if(s_slots[index].state==ROW_PREVIEW_EMPTY){
            strlcpy(s_slots[index].file,entries[i].path,sizeof(s_slots[index].file));s_slots[index].revision=revisions[i];s_slots[index].state=ROW_PREVIEW_IDLE;break;
        }
    }

    xQueueReset(s_queue);
    xSemaphoreGive(s_lock);
    if (s_publish_timer) lv_timer_pause(s_publish_timer);

    if (!s_worker_started) {
        BaseType_t result = xTaskCreatePinnedToCore(
            preview_worker,
            "files_preview",
            8192,
            NULL,
            3,
            NULL,
            0);

        s_worker_started = result == pdPASS;
        if (!s_worker_started) {
            ESP_LOGE(TAG, "Worker task creation failed");
        }
    }
}

void files_row_preview_suspend(void)
{
    if (!s_slots || !s_lock || !s_queue) return;
    if (s_publish_timer) {
        lv_timer_delete(s_publish_timer);
        s_publish_timer = NULL;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (++s_generation == 0) s_generation = 1;
    s_ready_cb = NULL;
    xQueueReset(s_queue);
    for (int index = 0; index < ROW_PREVIEW_SLOT_COUNT; ++index) {
        row_preview_slot_t *slot = &s_slots[index];
        if (slot->state != ROW_PREVIEW_READY) {
            reset_slot_image(slot);
            slot->state = ROW_PREVIEW_EMPTY;
        }
    }
    xSemaphoreGive(s_lock);
}

void files_row_preview_retry_failed(void)
{
    if (!s_worker_started) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int index = 0; index < ROW_PREVIEW_SLOT_COUNT; ++index) {
        if (s_slots[index].state == ROW_PREVIEW_FAILED)
            s_slots[index].state = ROW_PREVIEW_IDLE;
    }
    xSemaphoreGive(s_lock);
}

void files_row_preview_request(const char *file)
{
    if (!file || !file[0] || strlen(file) >= sizeof(s_slots[0].file) ||
        !ensure_runtime() || !s_worker_started) {
        return;
    }

    row_preview_job_t job = {
        .slot = -1,
        .generation = 0,
    };
    const lv_image_dsc_t *ready_image = NULL;
    files_row_preview_ready_cb_t ready_cb = NULL;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    if(!s_ready_cb || s_profile_generation!=moonraker_config_generation()){xSemaphoreGive(s_lock);return;}

    for (int index = 0; index < ROW_PREVIEW_SLOT_COUNT; ++index) {
        if (s_slots[index].generation == s_generation &&
            s_slots[index].state != ROW_PREVIEW_EMPTY &&
            strcmp(s_slots[index].file, file) == 0) {
            if (s_slots[index].state == ROW_PREVIEW_READY) {
                ready_image = &s_slots[index].image;
                ready_cb = s_ready_cb;
            }
            if(s_slots[index].state==ROW_PREVIEW_IDLE){
                s_slots[index].state=ROW_PREVIEW_QUEUED;job.slot=index;job.generation=s_generation;break;
            }
            xSemaphoreGive(s_lock);

            if (ready_image && ready_cb) {
                ready_cb(file, ready_image);
            }
            return;
        }
    }

    for (int index = 0; job.slot < 0 && index < ROW_PREVIEW_SLOT_COUNT; ++index) {
        if (s_slots[index].state == ROW_PREVIEW_EMPTY) {
            strlcpy(s_slots[index].file, file, sizeof(s_slots[index].file));
            s_slots[index].generation = s_generation;
            s_slots[index].state = ROW_PREVIEW_QUEUED;
            s_slots[index].revision = 0;
            job.slot = index;
            job.generation = s_generation;
            break;
        }
    }

    /* Queue under the slot lock so begin() cannot reset the queue between
     * reserving this slot and submitting its job. Preserve it for retry. */
    if (job.slot >= 0) {
        if (!s_publish_timer)
            s_publish_timer = lv_timer_create(publish_previews, 50, NULL);
        if (s_publish_timer && xQueueSend(s_queue, &job, 0) == pdTRUE)
            lv_timer_resume(s_publish_timer);
        else
            s_slots[job.slot].state = ROW_PREVIEW_IDLE;
    }
    xSemaphoreGive(s_lock);
}
