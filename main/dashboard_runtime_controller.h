#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "lvgl.h"
#include "printer_layer_resolver.h"

typedef struct {
    printer_layer_metadata_t layer_metadata;
    uint32_t layer_job_revision, layer_generation;
    const double *remaining_seconds;
    uint32_t estimate_job_revision;


    lv_obj_t **dashboard_canvas;
    lv_obj_t **dashboard_image;

    char *last_print_state;
    size_t last_print_state_size;

    bool preview_network_ready;
    bool (*live_preview_ready)(const char *file, uint32_t job);
    void (*request_live_preview)(const char *file, uint32_t job);
    void (*cancel_live_preview)(void);
} dashboard_runtime_context_t;

void dashboard_runtime_controller_tick(
    const dashboard_runtime_context_t *context);
