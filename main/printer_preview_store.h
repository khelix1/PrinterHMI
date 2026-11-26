#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Persistent profile-owned preview snapshots.
 *
 * PSRAM remains the live authority. This module stores one compressed PNG
 * plus endpoint/file identity per profile and restores one slot per call from
 * the existing runtime worker. It creates no task or timer.
 * Restore owns its display locking, keeps SD I/O outside that lock and never
 * replaces a newer cached image published while the SD read was in progress.
 */
/* Worker only. The connection revision must come from the preview request. */
bool printer_preview_store_store_png(
    int profile_index,
    const char *expected_host,
    int expected_port,
    const char *file,
    const uint8_t *png,
    size_t png_size,
    uint32_t connection_revision);

void printer_preview_store_restore_one(bool sd_available);
void printer_preview_store_reset_restore(void);
/* Request SD erasure; callable by the display owner without filesystem I/O. */
void printer_preview_store_invalidate(int profile_index);
