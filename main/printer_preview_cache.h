#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"

/*
 * Profile-indexed rendered preview cache.
 *
 * Workers can hand off decoded RGB565. UI consumers only see a completed,
 * profile-validated image descriptor.
 *
 * All functions must be called while the LVGL/display lock is held.
 * Pixels use PSRAM only, with each profile capped at the shared small preview
 * dimensions. Descriptor addresses remain stable; consumers rebind on revision.
 * Invalidation retains storage while old widgets may still reference it.
 */
bool printer_preview_cache_publish_active(
    const char *file,
    const uint16_t *pixels,
    int width,
    int height);

/* Transfer a packed, PSRAM-owned RGB565 buffer on success. On failure
 * the caller still owns it. The allocation must cover width * height pixels. */
bool printer_preview_cache_take_pixels(
    int profile_index, const char *expected_host, int expected_port,
    const char *file, uint16_t **pixels, int width, int height);

bool printer_preview_cache_publish_png(
    int profile_index,
    const char *expected_host,
    int expected_port,
    const char *file,
    const uint8_t *png,
    size_t png_size,
    int width,
    int height);

bool printer_preview_cache_matches(
    int profile_index,
    const char *file);

const lv_image_dsc_t *printer_preview_cache_image(
    int profile_index,
    const char **file_out,
    uint32_t *revision_out);

void printer_preview_cache_invalidate(int profile_index);
/* Detach all consumer widgets before resetting/freeing their backing buffers. */
void printer_preview_cache_reset(void);
