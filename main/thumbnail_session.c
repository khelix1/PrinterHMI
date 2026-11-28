#include "thumbnail_session.h"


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
