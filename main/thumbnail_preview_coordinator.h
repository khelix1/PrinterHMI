#pragma once

#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"

typedef void (*thumbnail_preview_coordinator_void_fn_t)(void);


typedef struct {
    const char *printer_state;
    const char *printer_file;

    uint32_t profile_generation;
    uint32_t print_job_revision;

    char *selected_print_file;
    size_t selected_print_file_size;

    char *selected_thumbnail_path;

    char *dashboard_canvas_file;
    char *printer_canvas_file;

    lv_obj_t **dashboard_canvas;
    lv_obj_t **dashboard_image;
    lv_obj_t **printer_canvas;
    lv_obj_t **printer_image;

    thumbnail_preview_coordinator_void_fn_t set_live_target;
    thumbnail_preview_coordinator_void_fn_t free_thumbnail;
    thumbnail_preview_coordinator_void_fn_t start_delayed;
} thumbnail_preview_coordinator_context_t;

void thumbnail_preview_coordinator_reset(void);

void thumbnail_preview_coordinator_update(
    thumbnail_preview_coordinator_context_t *context);
