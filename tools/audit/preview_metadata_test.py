#!/usr/bin/env python3
"""Exercise actual SD preview metadata readers with malformed documents."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'main/printer_preview_store.c').read_text()
def function(declaration):
    start = source.index('static ' + declaration + '(')
    return source[start:source.index('\n}\n', start) + 3]
production = '\n'.join(function(declaration) for declaration in (
    'void make_path', 'bool read_metadata_line', 'bool read_number',
    'bool read_identity', 'bool is_png', 'bool load_record'))
fixture = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#define STORE_DIR "."
#define MOONRAKER_CONFIG_HOST_LENGTH 64
#define PREVIEW_MAX_BYTES 8192
#define heap_caps_malloc(size,caps) malloc(size)
#define heap_caps_free free
static bool thumbnail_manager_load_cache_file(const char *path,uint8_t **png,size_t *size){
 assert(!strcmp(path,"./profile_0.png"));
 (void)png;(void)size;
 return true;
}
'''
checks = r'''
static bool parse(const char *data,size_t size,const char *host,int port){
  FILE *f=fopen("profile_0.meta","wb");assert(f);assert(fwrite(data,1,size,f)==size);
  assert(!fclose(f));
  char file[161];uint8_t *png=NULL;size_t png_size=0;bool retry=false;
  bool ok=load_record(0,host,port,0,file,sizeof(file),&png,&png_size,&retry);
  assert(!retry&&!png&&!png_size);
  return ok;
}
static void invalid(const char *data){assert(!parse(data,strlen(data),"printer.local",7125));}
int main(void){
  const char *valid="PRINTERHMI_PREVIEW_V1\nprinter.local\n7125\npart.gcode\n";
  assert(parse(valid,strlen(valid),"printer.local",7125));
  const char *crlf="PRINTERHMI_PREVIEW_V1\r\nprinter.local\r\n65535\r\npart.gcode\r\n";
  assert(parse(crlf,strlen(crlf),"printer.local",65535));
 const char *ports[]={"0","65536","-1","+7125"," 7125","7125x","7125 ","","999999999999999999999999999999"};
  char data[512];
  for(unsigned i=0;i<sizeof(ports)/sizeof(ports[0]);i++){
   FILE *identity=tmpfile();assert(identity);
   fprintf(identity,"printer.local\n%s\npart.gcode\n",ports[i]);rewind(identity);
   char parsed_host[65],parsed_file[161];int port=123;
   assert(!read_identity(identity,parsed_host,sizeof(parsed_host),&port,parsed_file,sizeof(parsed_file))&&port==123);
   assert(!fclose(identity));
   snprintf(data,sizeof(data),"PRINTERHMI_PREVIEW_V1\nprinter.local\n%s\npart.gcode\n",ports[i]);invalid(data);
 }
 invalid("PRINTERHMI_PREVIEW_V2\nprinter.local\n7125\npart.gcode\n");
 invalid("PRINTERHMI_PREVIEW_V1\nprinter.local\n7125\npart.gcode");
 invalid("PRINTERHMI_PREVIEW_V1\nprinter.local\n7125\npart.gcode\nextra\n");
 invalid("PRINTERHMI_PREVIEW_V1\n\n7125\npart.gcode\n");
 invalid("PRINTERHMI_PREVIEW_V1\nprinter.local\n7125\n\n");
 char binary[]="PRINTERHMI_PREVIEW_V1\nprinter.local\n7125\npart.gcode\0hidden\n";
  assert(!parse(binary,sizeof(binary)-1,"printer.local",7125));
  char host[65],file[161];memset(host,'h',63);host[63]=0;memset(file,'f',159);file[159]=0;
  snprintf(data,sizeof(data),"PRINTERHMI_PREVIEW_V1\n%s\n1\n%s\n",host,file);
  assert(parse(data,strlen(data),host,1));
  host[63]='h';host[64]=0;snprintf(data,sizeof(data),"PRINTERHMI_PREVIEW_V1\n%s\n1\n%s\n",host,file);
  assert(!parse(data,strlen(data),host,1));
  host[63]=0;file[159]='f';file[160]=0;snprintf(data,sizeof(data),"PRINTERHMI_PREVIEW_V1\n%s\n1\n%s\n",host,file);
  assert(!parse(data,strlen(data),host,1));
 puts("PASS: preview metadata strict ports, full field widths, CRLF, truncation, embedded NUL and trailing-data rejection");
}
'''
with tempfile.TemporaryDirectory(prefix='preview-metadata-') as directory:
    p = Path(directory)
    (p / 'test.c').write_text(fixture + production + checks)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-pie', '-no-pie',
                    str(p / 'test.c'), '-o', str(p / 'test')], check=True)
    subprocess.run([str(p / 'test')], check=True, cwd=p,
                   env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'})
