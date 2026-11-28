#pragma once

#include <stdbool.h>

typedef void (*printer_file_controller_popup_cb_t)(void);

/* Reject unrepresentable paths before changing the selection or preview. */
bool printer_file_controller_select_file(
    const char *path,
    printer_file_controller_popup_cb_t show_detail_popup);
