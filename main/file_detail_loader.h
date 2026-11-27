#pragma once

#include "files_preview_identity.h"

#include <stdbool.h>

typedef void (*file_detail_loader_ready_cb_t)(
    const char *file,
    bool metadata_ok,
    const char *metadata_text,
    const char *thumbnail_path,
    files_preview_revision_t revision);

/* Start and cancel on the LVGL thread. Results are delivered on that thread. */
bool file_detail_loader_start(
    const char *host,
    int port,
    const char *api_key,
    const char *file,
    file_detail_loader_ready_cb_t ready_cb);
void file_detail_loader_cancel(void);
