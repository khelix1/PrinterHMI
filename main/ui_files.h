#include "lvgl.h"
#include "ui_thumbnail.h"
#pragma once

void ui_files_show(void);
void ui_files_hide(void);
void ui_files_refresh(void);

typedef void (*ui_files_refresh_cb_t)(void);
typedef void (*ui_files_select_cb_t)(const char *path);
typedef void (*ui_files_preview_cb_t)(const char *path);
typedef void (*ui_files_search_cb_t)(const char *query);
typedef void (*ui_files_action_cb_t)(void);
typedef void (*ui_files_folder_cb_t)(const char *path);

void ui_files_set_status(const char *text);
void ui_files_set_refresh_notice(const char *message);
int32_t ui_files_list_scroll_y(void);
void ui_files_restore_list_scroll(int32_t y);
lv_obj_t *ui_files_get_popup(void);
void ui_files_set_callbacks(ui_files_refresh_cb_t refresh_cb,
                                ui_files_select_cb_t select_cb,
                                ui_files_preview_cb_t preview_cb);
void ui_files_set_file_thumbnail(const char *path,
                                     const lv_image_dsc_t *image);
void ui_files_retry_missing_previews(void);
void ui_files_clear_rows(void);
void ui_files_add_file_entry(const char *path,
                                 double size,
                                 double modified,
                                 int y);
void ui_files_add_folder_button(const char *name,
                                    const char *path,
                                    int y);
void ui_files_set_breadcrumb(const char *path);
void ui_files_set_sort_text(const char *text);
void ui_files_set_search_text(const char *text);
void ui_files_set_close_callback(ui_files_action_cb_t callback);
void ui_files_set_browser_callbacks(
    ui_files_search_cb_t search_cb,
    ui_files_action_cb_t sort_cb,
    ui_files_folder_cb_t folder_cb,
    ui_files_action_cb_t up_cb);

typedef void (*ui_files_detail_cb_t)(void);
/* Return true if queued or completed. Copy the path before returning if needed later. */
typedef bool (*ui_files_start_cb_t)(const char *filename, uint32_t request,
                                   uint32_t generation, uint32_t job);

void ui_files_show_detail_popup(const char *filename_text,
                                    const char *metadata_text,
                                    lv_obj_t **thumb_box_out,
                                    ui_thumbnail_t **thumb_view_out,
                                    ui_files_detail_cb_t cancel_cb,
                                    ui_files_start_cb_t start_cb);
void ui_files_close_detail_popup(void);
bool ui_files_detail_is_open(void);
/* Embedded Studio previews allow row updates; modal dialogs defer them. */
bool ui_files_can_refresh_rows(void);
void ui_files_update_detail_metadata(const char *metadata_text,
                                         bool ready);

/* Finish on the display thread. True permits navigation after an accepted start. */
bool ui_files_print_complete(uint32_t request, bool started, bool uncertain,
                             const char *message);
void ui_files_print_feedback(const char *message);
