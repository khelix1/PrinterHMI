#!/usr/bin/env python3
"""Exercise the full preview-store module with concurrent-publish/lock fixtures."""
from pathlib import Path
import argparse
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--source', type=Path, default=root / 'main/printer_preview_store.c')
args = parser.parse_args()
headers = {
    'lvgl.h': '#pragma once\n#include <stdint.h>\n#include <stddef.h>\n#define LV_USE_LODEPNG 1\ntypedef struct {int unused;} lv_image_dsc_t;\n',
    'bsp/esp-bsp.h': '#pragma once\n#include <stdbool.h>\nbool bsp_display_lock(unsigned);\nvoid bsp_display_unlock(void);\n',
    'bsp/display.h': '#pragma once\n',
    'esp_heap_caps.h': '#pragma once\n#include <stddef.h>\nvoid heap_caps_free(void *);\nvoid *heap_caps_malloc(size_t,unsigned);\n#define MALLOC_CAP_SPIRAM 1\n#define MALLOC_CAP_8BIT 2\n',
    'esp_log.h': '#pragma once\n#define ESP_LOGI(tag,...) ((void)(tag))\n',
    'compat.h': '#include <stddef.h>\nsize_t strlcpy(char *,const char *,size_t);\n',
}
fixture = r'''
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "printer_preview_store.h"
#include "esp_heap_caps.h"
#include "printer_preview_cache.h"
#include "moonraker_config_controller.h"
static moonraker_profile_t profile;
static bool locked, ready;
static unsigned lock_calls,fail_lock_at,publishes,loads,allocations,frees;
static int load_hook;
static uint32_t generation=1, connection_revision, preview_scope;
static unsigned decodes;
static int save_hook, rename_mode, staged_renames;
static const uint8_t png_a[]={137,'P','N','G',13,10,26,10,0xa1};
static const uint8_t png_b[]={137,'P','N','G',13,10,26,10,0xb2};
static unsigned sample;
int __real_rename(const char *,const char *);
int __real_fsync(int);
int __wrap_rename(const char *from,const char *to)
{
 assert(!locked);
 if(rename_mode && !strcmp(from,"previews/profile_0.bin.tmp")
     && !strcmp(to,"previews/profile_0.bin")) {
    staged_renames++;
    if(access(to,F_OK)==0){errno=EEXIST;return -1;}
    if(rename_mode==2){errno=EIO;return -1;}
 }
 return __real_rename(from,to);
}
int __wrap_fsync(int fd)
{
 assert(!locked);
 if(save_hook==1){errno=EIO;return -1;}
 if(save_hook==2)connection_revision++;
 if(save_hook==3) {
    assert(!printer_preview_store_store_png(0,"printer.local",7125,"concurrent.gcode",
        png_b,sizeof(png_b),connection_revision));
    printer_preview_store_restore_one(true);
 }
 if(save_hook==4)printer_preview_store_invalidate(0);
 return __real_fsync(fd);
}
static lv_image_dsc_t image;
static char published[160];
size_t strlcpy(char *out,const char *in,size_t size){size_t n=strlen(in);if(size)snprintf(out,size,"%s",in);return n;}
bool bsp_display_lock(unsigned timeout){assert(!locked&&(timeout==50||timeout==1000));lock_calls++;if(lock_calls==fail_lock_at)return false;locked=true;return true;}
void bsp_display_unlock(void){assert(locked);locked=false;}
const moonraker_profile_t *moonraker_config_profile(int index){return index==0?&profile:NULL;}
int moonraker_config_active_profile_index(void){return 0;}
uint32_t moonraker_config_generation(void){return generation;}
const lv_image_dsc_t *printer_preview_cache_image(int index,const char **file,uint32_t *revision){assert(locked&&index==0);(void)file;(void)revision;return ready?&image:NULL;}
uint32_t moonraker_config_preview_scope(int i){assert(i>=0&&i<4);return preview_scope;}
uint32_t moonraker_config_connection_revision(int i){assert(i>=0&&i<4);return connection_revision;}
bool thumbnail_render_png_rgb565_aspect(const uint8_t *data,size_t size,uint16_t *pixels,int w,int h,int *pw,int *ph){
 assert(!locked&&data&&(size==8||size==9)&&pixels&&w==286&&h==215);decodes++;
 sample=size==9?data[8]:0;
 if(load_hook==3)connection_revision++;
 if(load_hook==4)return false;
 if(load_hook==5)printer_preview_store_invalidate(0);
 *pw=2;*ph=1;pixels[0]=0xabcd;return true;
}
bool printer_preview_cache_take_pixels(int index,const char *host,int port,const char *file,uint16_t **pixels,int w,int h){
 assert(locked&&index==0&&!strcmp(host,profile.host)&&port==profile.port&&w==2&&h==1&&(*pixels)[0]==0xabcd);
 publishes++;ready=true;snprintf(published,sizeof(published),"%s",file);
 heap_caps_free(*pixels);*pixels=NULL;return true;
}
void *heap_caps_malloc(size_t n,unsigned flags){assert(!locked&&flags==3);void *p=malloc(n);assert(p);allocations++;return p;}
void heap_caps_free(void *p){if(p)frees++;free(p);}
bool thumbnail_manager_load_cache_file(const char *path,uint8_t **out,size_t *size){
 assert(!locked&&!strcmp(path,"previews/profile_0.png"));loads++;*out=malloc(8);assert(*out);allocations++;*size=8;
 if(load_hook==1)ready=true; /* The live worker publishes during SD I/O. */
 if(load_hook==2){generation++;strcpy(profile.host,"new-printer.local");}
 return true;
}
static void reset(void){assert(!locked&&allocations==frees);profile=(moonraker_profile_t){.configured=true,.port=7125};strcpy(profile.host,"printer.local");ready=false;lock_calls=fail_lock_at=publishes=loads=allocations=frees=decodes=0;load_hook=save_hook=rename_mode=staged_renames=sample=0;published[0]=0;generation++;printer_preview_store_reset_restore();}
static void metadata(const char *file){FILE *f=fopen("previews/profile_0.meta","wb");assert(f);fprintf(f,"PRINTERHMI_PREVIEW_V1\nprinter.local\n7125\n%s\n",file);assert(!fclose(f));}
static void retry_cycle(void){for(int i=0;i<4;i++)printer_preview_store_restore_one(true);}
int main(int argc,char **argv){
 assert(argc==2&&!chdir(argv[1])&&!mkdir("previews",0700));metadata("old.gcode");
 reset();printer_preview_store_restore_one(true);assert(publishes==1&&loads==1&&allocations==frees&&!strcmp(published,"old.gcode"));
 reset();ready=true;printer_preview_store_restore_one(true);assert(!loads&&!publishes);
 reset();load_hook=1;printer_preview_store_restore_one(true);assert(loads==1&&!publishes&&allocations==frees);
 reset();fail_lock_at=1;printer_preview_store_restore_one(true);assert(!loads&&!publishes);
 fail_lock_at=0;retry_cycle();assert(loads==1&&publishes==1);
 reset();fail_lock_at=2;printer_preview_store_restore_one(true);assert(loads==1&&!publishes&&allocations==frees);
 fail_lock_at=0;retry_cycle();assert(loads==2&&publishes==1&&allocations==frees);
 reset();load_hook=2;printer_preview_store_restore_one(true);assert(!publishes&&allocations==frees);
 reset();load_hook=3;printer_preview_store_restore_one(true);assert(decodes==1&&!publishes&&allocations==frees);
 reset();load_hook=4;printer_preview_store_restore_one(true);assert(decodes==1&&lock_calls==1&&!publishes&&allocations==frees);
 reset();metadata("part.gcode\nextra");printer_preview_store_restore_one(true);assert(!loads&&!publishes);
 metadata("old.gcode");reset();
 uint8_t signature[]={137,'P','N','G',13,10,26,10};
 assert(!printer_preview_store_store_png(0,"printer.local",7125,"bad\nfile",signature,8,connection_revision));
 assert(!printer_preview_store_store_png(0,"printer.local",7125,"bad\rfile",signature,8,connection_revision));
 char long_file[161];memset(long_file,'f',160);long_file[160]=0;
 assert(!printer_preview_store_store_png(0,"printer.local",7125,long_file,signature,8,connection_revision));
 assert(allocations==frees&&!locked);
 reset();
 FILE *v2=fopen("previews/profile_0.bin","wb");assert(v2);
 fputs("PRINTERHMI_PREVIEW_V2\nprinter.local\n7125\nprevious.gcode\n9\n",v2);
 assert(fwrite(png_b,1,sizeof(png_b),v2)==sizeof(png_b)&&!fclose(v2));
 printer_preview_store_restore_one(true);
 assert(!loads&&publishes==1&&sample==0xb2&&!strcmp(published,"previous.gcode"));
 reset();
 /* A fully written V3 record binds the filename to the exact bytes and
  * replaces V1 only after committing. A restore does not consult V1. */
 assert(printer_preview_store_store_png(0,"printer.local",7125,"new.gcode",png_a,sizeof(png_a),connection_revision));
 assert(access("previews/profile_0.meta",F_OK)!=0);
 reset();printer_preview_store_restore_one(true);
 assert(!loads&&publishes==1&&sample==0xa1&&!strcmp(published,"new.gcode"));

 /* Flash/FAT style rename failure or SD flush failure retains the old record. */
 reset();rename_mode=2;
 assert(!printer_preview_store_store_png(0,"printer.local",7125,"next.gcode",png_b,sizeof(png_b),connection_revision));
 assert(staged_renames==2&&access("previews/profile_0.bin.tmp",F_OK)!=0);
 reset();save_hook=1;
 assert(!printer_preview_store_store_png(0,"printer.local",7125,"next.gcode",png_b,sizeof(png_b),connection_revision));
 printer_preview_store_restore_one(true);
 assert(publishes==1&&sample==0xa1&&!strcmp(published,"new.gcode"));

 /* A concurrent worker cannot read or replace a half-written record. */
 reset();save_hook=3;rename_mode=1;
 assert(printer_preview_store_store_png(0,"printer.local",7125,"next.gcode",png_b,sizeof(png_b),connection_revision));
 assert(staged_renames==2&&!publishes&&!decodes);
 reset();assert(rename("previews/profile_0.bin","previews/profile_0.bak")==0);
 printer_preview_store_restore_one(true);
 assert(publishes==1&&sample==0xb2&&!strcmp(published,"next.gcode"));

 /* A profile edit during the write discards its staged preview. */
 reset();save_hook=2;
 assert(!printer_preview_store_store_png(0,"printer.local",7125,"stale.gcode",png_a,sizeof(png_a),connection_revision));
 assert(access("previews/profile_0.bin",F_OK)!=0&&access("previews/profile_0.bin.tmp",F_OK)!=0);
 printer_preview_store_restore_one(true);assert(publishes==1&&sample==0xb2);

 /* Invalidated work cannot publish after its decode finishes. Erase is
  * deferred so UI dispatch returns without touching the filesystem. */
 reset();load_hook=5;printer_preview_store_restore_one(true);
 assert(decodes==1&&!publishes&&access("previews/profile_0.bak",F_OK)==0);
 retry_cycle();assert(access("previews/profile_0.bak",F_OK)!=0);
 reset();metadata("legacy.gcode");
 FILE *corrupt=fopen("previews/profile_0.bin","wb");assert(corrupt);
 fputs("PRINTERHMI_PREVIEW_V2\nprinter.local\n7125\nwrong.gcode\n524289\n",corrupt);
 assert(!fclose(corrupt));
 printer_preview_store_restore_one(true);assert(!loads&&!decodes&&!publishes);
 reset();save_hook=4;
 assert(!printer_preview_store_store_png(0,"printer.local",7125,"retired.gcode",png_a,sizeof(png_a),connection_revision));
 printer_preview_store_restore_one(true);
 assert(!publishes&&access("previews/profile_0.bin",F_OK)!=0&&access("previews/profile_0.meta",F_OK)!=0);
 reset();metadata("legacy.gcode");preview_scope=7;
 printer_preview_store_restore_one(true);assert(!loads&&!publishes);
 reset();
 assert(printer_preview_store_store_png(0,"printer.local",7125,"scoped.gcode",png_a,sizeof(png_a),connection_revision));
 reset();printer_preview_store_restore_one(true);assert(publishes==1&&sample==0xa1);
 reset();preview_scope++;
 printer_preview_store_restore_one(true);assert(!loads&&!publishes&&!decodes);
 reset();preview_scope=UINT32_MAX;
 assert(!printer_preview_store_store_png(0,"printer.local",7125,"unknown.gcode",png_b,sizeof(png_b),connection_revision));
 printer_preview_store_restore_one(true);assert(!loads&&!publishes);
 assert(allocations==frees&&!locked);
 puts("PASS: scoped V3 snapshots, V1/V2 compatibility, interrupted FAT rename recovery, producer exclusion, profile edits and deferred erase");
}
'''
with tempfile.TemporaryDirectory(prefix='preview-restore-') as directory:
    p = Path(directory)
    for name, content in headers.items():
        path = p / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content)
    source = args.source.read_text().replace('#define STORE_DIR "/sdcard/hmi/profile_previews"', '#define STORE_DIR "previews"')
    (p / 'store.c').write_text(source)
    (p / 'test.c').write_text(fixture)
    subprocess.run(['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-pie', '-no-pie',
                    '-include', str(p / 'compat.h'), '-I', str(p), '-I', str(root / 'main'),
                    str(p / 'test.c'), str(p / 'store.c'), '-Wl,--wrap=rename,--wrap=fsync', '-o', str(p / 'test')], check=True)
    subprocess.run([str(p / 'test'), str(p)], check=True,
                   env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'})
