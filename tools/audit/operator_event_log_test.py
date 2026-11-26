#!/usr/bin/env python3
"""Check the production event ring and the oldest-first UI snapshot."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as directory:
    tmp = Path(directory)
    (tmp / "freertos").mkdir()
    (tmp / "freertos/FreeRTOS.h").write_text("""
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(mux) ((void)(mux))
#define portEXIT_CRITICAL(mux) ((void)(mux))
""")
    (tmp / "esp_heap_caps.h").write_text("""
#include <stdlib.h>
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_SPIRAM 2
#define MALLOC_CAP_8BIT 4
#define heap_caps_calloc(n, s, flags) calloc(n, s)
""")
    (tmp / "esp_timer.h").write_text("#define esp_timer_get_time() (1000000LL)\n")
    (tmp / "esp_log.h").write_text("""
#define ESP_LOGI(tag, ...) ((void)(tag))
#define ESP_LOGE ESP_LOGI
#define ESP_LOGW ESP_LOGI
""")
    test = tmp / "test.c"
    test.write_text(r'''
#include <assert.h>
#include <string.h>
#include "operator_event_log.h"

int main(void)
{
    operator_event_t rows[OPERATOR_EVENT_LOG_CAPACITY];
    size_t count;
    assert(operator_event_log_snapshot(rows,SIZE_MAX,0,&count)&&!count);
    assert(operator_event_log_init());
    for (unsigned i=1;i<=40;i++) operator_event_log_add(OPERATOR_EVENT_INFO,"Event %u",i);
    assert(operator_event_log_snapshot(rows,0,0,&count)&&count==40);
    for (size_t i=0;i<count;i++) assert(rows[i].sequence==i+1);
    assert(!operator_event_log_snapshot(rows,40,40,&count));
    for (unsigned i=41;i<=47;i++) operator_event_log_add(OPERATOR_EVENT_WARNING,"Event %u",i);
    assert(operator_event_log_snapshot(rows,40,40,&count)&&count==40);
    for (size_t i=0;i<count;i++) assert(rows[i].sequence==i+8);
    assert(!strcmp(rows[39].message,"Event 47")&&rows[39].level==OPERATOR_EVENT_WARNING);
    operator_event_log_clear();
    assert(operator_event_log_snapshot(rows,40,47,&count)&&!count);
    assert(!operator_event_log_snapshot(rows,0,0,&count));
    operator_event_log_add(OPERATOR_EVENT_ERROR,"New event");
    assert(operator_event_log_snapshot(rows,0,0,&count)&&count==1&&rows[0].sequence==48);
}
''')
    exe = tmp / "event_log_test"
    subprocess.run([
        "cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(tmp),
        "-I", str(root / "main"), str(test), str(root / "main/operator_event_log.c"),
        "-o", str(exe),
    ], check=True)
    subprocess.run([str(exe)], check=True)
    print("PASS: consistent event snapshots, wrap order, unchanged read, clear and sequence continuity")
