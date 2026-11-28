#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

typedef struct {
    const char *printer_state;
    const char *printer_file;

    uint32_t profile_generation;
    uint32_t print_job_revision;

    char *dashboard_canvas_file;
    char *printer_canvas_file;

    lv_obj_t **dashboard_canvas;
    lv_obj_t **dashboard_image;
    lv_obj_t **printer_canvas;
    lv_obj_t **printer_image;

    bool (*live_preview_ready)(const char *file, uint32_t job);
    void (*request_live_preview)(const char *file, uint32_t job);
} thumbnail_preview_coordinator_context_t;

void thumbnail_preview_coordinator_reset(void);

void thumbnail_preview_coordinator_update(
    thumbnail_preview_coordinator_context_t *context);
