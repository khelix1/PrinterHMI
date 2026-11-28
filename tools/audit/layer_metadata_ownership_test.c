#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "thumbnail_session.c"

int main(void)
{
    char *file = thumbnail_session_selected_file();
    char *path = thumbnail_session_selected_thumbnail_path();
    snprintf(file,thumbnail_session_selected_file_size(),"folder/job.gcode");
    snprintf(path,thumbnail_session_selected_thumbnail_path_size(),"folder/.thumbs/job.png");
    thumbnail_session_clear_thumbnail_path();
    assert(!path[0]&&file[0]);
    thumbnail_session_clear_selected_file();
    assert(!file[0]);
    puts("PASS: clearing the File Details thumbnail path and selected filename is independent");
}
