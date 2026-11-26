#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "thumbnail_session.c"

static unsigned invalidated, cleared;
void thumbnail_manager_mark_pending(void){assert(invalidated==cleared);invalidated++;}
void thumbnail_manager_clear_png(void){assert(invalidated==cleared+1);cleared++;}

int main(void)
{
    char *file = thumbnail_session_selected_file();
    char *path = thumbnail_session_selected_thumbnail_path();
    snprintf(file,thumbnail_session_selected_file_size(),"folder/job.gcode");
    snprintf(path,thumbnail_session_selected_thumbnail_path_size(),"folder/.thumbs/job.png");
    thumbnail_session_clear_png_buffer();
    assert(invalidated==1&&cleared==1&&!strcmp(file,"folder/job.gcode")&&path[0]);
    thumbnail_session_clear_thumbnail_path();
    assert(!path[0]&&file[0]);
    thumbnail_session_clear_selected_file();
    assert(!file[0]);
    thumbnail_session_free_thumbnail();
    assert(invalidated==2&&cleared==2);
    puts("PASS: thumbnail session retires download before clearing preview bytes and preserves owned file/path until explicitly cleared");
}
