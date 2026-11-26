#include "thumbnail_session.h"


#include "esp_err.h"
#include "esp_log.h"
#include "nvs.h"

#include "thumbnail_manager.h"

static const char *TAG = "thumbnail_session";

static char s_selected_file[160] = "";
static char s_selected_thumbnail_path[192] = "";
static char s_metadata_info[1024] = "";

char *thumbnail_session_selected_file(void)
{
    return s_selected_file;
}

size_t thumbnail_session_selected_file_size(void)
{
    return sizeof(s_selected_file);
}

char *thumbnail_session_selected_thumbnail_path(void)
{
    return s_selected_thumbnail_path;
}

size_t thumbnail_session_selected_thumbnail_path_size(void)
{
    return sizeof(s_selected_thumbnail_path);
}

char *thumbnail_session_metadata_info(void)
{
    return s_metadata_info;
}

size_t thumbnail_session_metadata_info_size(void)
{
    return sizeof(s_metadata_info);
}

void thumbnail_session_clear_selected_file(void)
{
    s_selected_file[0] = '\0';
}

void thumbnail_session_clear_thumbnail_path(void)
{
    s_selected_thumbnail_path[0] = '\0';
}

void thumbnail_session_clear_png_buffer(void)
{
    thumbnail_manager_mark_pending();
    thumbnail_manager_clear_png();
}

void thumbnail_session_free_thumbnail(void)
{
    thumbnail_session_clear_png_buffer();
}

void thumbnail_session_save_last_selected_file(void)
{
    if (!s_selected_file[0]) {
        return;
    }

    nvs_handle_t handle;
    esp_err_t error =
        nvs_open("hmi", NVS_READWRITE, &handle);

    if (error != ESP_OK) {
        ESP_LOGW(TAG,
                 "NVS last_file open failed: %s",
                 esp_err_to_name(error));
        return;
    }

    error = nvs_set_str(handle,
                        "last_file",
                        s_selected_file);

    if (error == ESP_OK) {
        error = nvs_commit(handle);
    }

    nvs_close(handle);

    if (error != ESP_OK) {
        ESP_LOGW(TAG,
                 "NVS last_file save failed: %s",
                 esp_err_to_name(error));
    }
}
