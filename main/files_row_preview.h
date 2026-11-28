#pragma once

#include <stdbool.h>

#include "lvgl.h"
#include "printer_files.h"

typedef void (*files_row_preview_ready_cb_t)(
    const char *file,
    const lv_image_dsc_t *image);

/*
 * Begin a new Files-page preview generation. Unchanged endpoint/revision RGB565 images are
 * reusable across list reloads; stale jobs are discarded
 * by generation number. Begin/request are called under the display lock.
 * Begin requires old row widgets to be detached; an LVGL timer publishes results.
 */
void files_row_preview_begin(
    const char *host,
    int port,
    const char *api_key,
    bool sd_available,
    const printer_file_entry_t *entries, size_t count,
    files_row_preview_ready_cb_t ready_cb);

/* Cancel queue and publication, retaining completed images for the next begin.
 * Called on the display thread. An HTTP transfer already in flight can finish. */
void files_row_preview_suspend(void);

/* An unchanged list refresh may retry the rows whose preview fetch failed. */
void files_row_preview_retry_failed(void);

/* Queue one visible file. Duplicate, ready, and in-flight requests are cheap. */
void files_row_preview_request(const char *file);
