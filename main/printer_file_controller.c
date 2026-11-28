#include "printer_file_controller.h"

#include <string.h>

#include "esp_log.h"

#include "thumbnail_session.h"

static const char *TAG = "printer_file_ctrl";

bool printer_file_controller_select_file(
    const char *path,
    printer_file_controller_popup_cb_t show_detail_popup)
{
    char *selected = thumbnail_session_selected_file();
    size_t capacity = thumbnail_session_selected_file_size();
    if (!path || !path[0] || !selected || !capacity) return false;
    size_t length = strnlen(path, capacity);
    if (length >= capacity) return false;
    /* The request may already refer to the selected-file buffer. */
    memmove(selected, path, length + 1);

    ESP_LOGI(
        TAG,
        "PRINTER_FILE_SELECTED %s",
        thumbnail_session_selected_file());

    if (show_detail_popup) {
        show_detail_popup();
    }
    return true;
}
