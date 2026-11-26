#!/usr/bin/env python3
"""Exercise the production LVGL 9 touchscreen port with simulated controller samples."""
import argparse
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--lvgl-dir", type=Path, required=True)
parser.add_argument("--lvgl-lib", type=Path, required=True)
args = parser.parse_args()
port = root / "components/espressif__esp_lvgl_port"

with tempfile.TemporaryDirectory(prefix="printerhmi-touch-poll-") as directory:
    temp = Path(directory)
    headers = {
        "esp_log.h": "#define ESP_LOGE(tag, ...) ((void)(tag))\n",
        "esp_err.h": """#pragma once
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERROR_CHECK(expr) do { if ((expr) != ESP_OK) abort(); } while (0)
""",
        "esp_check.h": """#define ESP_GOTO_ON_ERROR(err, target, tag, ...) do { \\
    if ((err) != ESP_OK) goto target; \\
} while (0)
""",
        "esp_timer.h": "",
        "sdkconfig.h": "#define CONFIG_ESP_LCD_TOUCH_MAX_POINTS 2\n",
        "esp_lcd_touch.h": """#pragma once
#include <stdint.h>
#include "esp_err.h"
#define GPIO_NUM_NC (-1)
typedef struct touch *esp_lcd_touch_handle_t;
struct touch { struct { int int_gpio_num; void *user_data; } config; };
typedef struct { uint16_t x, y; } esp_lcd_touch_point_data_t;
typedef void (*touch_cb)(esp_lcd_touch_handle_t);
esp_err_t esp_lcd_touch_register_interrupt_callback_with_data(esp_lcd_touch_handle_t, touch_cb, void *);
esp_err_t esp_lcd_touch_register_interrupt_callback(esp_lcd_touch_handle_t, touch_cb);
esp_err_t esp_lcd_touch_read_data(esp_lcd_touch_handle_t);
esp_err_t esp_lcd_touch_get_data(esp_lcd_touch_handle_t, esp_lcd_touch_point_data_t *, uint8_t *, uint8_t);
""",
        "esp_lvgl_port.h": """#pragma once
#include <assert.h>
#include <stdlib.h>
#include "lvgl.h"
#include "esp_lcd_touch.h"
#define ESP_LVGL_PORT_TOUCH_COMPONENT 1
#define IRAM_ATTR
#define LVGL_PORT_EVENT_TOUCH 2
typedef struct {
    lv_display_t *disp;
    esp_lcd_touch_handle_t handle;
    struct { float x, y; } scale;
} lvgl_port_touch_cfg_t;
lv_indev_t *lvgl_port_add_touch(const lvgl_port_touch_cfg_t *);
esp_err_t lvgl_port_remove_touch(lv_indev_t *);
bool lvgl_port_lock(uint32_t);
void lvgl_port_unlock(void);
esp_err_t lvgl_port_task_wake(int, void *);
""",
    }
    for name, content in headers.items():
        (temp / name).write_text(content)
    test = temp / "test.c"
    test.write_text(r'''
#include "esp_lvgl_port.h"
#include "esp_lvgl_port_priv.h"

static unsigned samples, clicks;
static bool short_press;
static uint32_t release_at;
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p)
{ (void)a; (void)p; lv_display_flush_ready(d); }
static void click(lv_event_t *e) { (void)e; ++clicks; }
static void delayed_refresh(lv_timer_t *t) { (void)t; lv_tick_inc(8); }
bool lvgl_port_lock(uint32_t timeout) { (void)timeout; return true; }
void lvgl_port_unlock(void) {}
esp_err_t lvgl_port_task_wake(int event, void *input)
{ (void)event; (void)input; return ESP_OK; }
esp_err_t esp_lcd_touch_register_interrupt_callback_with_data(esp_lcd_touch_handle_t t, touch_cb cb, void *data)
{ (void)cb; t->config.user_data=data; return ESP_OK; }
esp_err_t esp_lcd_touch_register_interrupt_callback(esp_lcd_touch_handle_t t, touch_cb cb)
{ (void)cb; t->config.user_data=NULL; return ESP_OK; }
esp_err_t esp_lcd_touch_read_data(esp_lcd_touch_handle_t t)
{ (void)t; ++samples; return ESP_OK; }
esp_err_t esp_lcd_touch_get_data(esp_lcd_touch_handle_t t, esp_lcd_touch_point_data_t *p,
                                uint8_t *n, uint8_t max)
{
    (void)t;
    assert(max > 0);
    *n = short_press && lv_tick_get() < release_at ? 1 : 0;
    if (*n) p[0]=(esp_lcd_touch_point_data_t){25,25};
    return ESP_OK;
}

int main(void)
{
    lv_init();
    lv_display_t *disp=lv_display_create(100,100);
    static uint8_t buffer[100*20*2];
    lv_display_set_buffers(disp,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp,flush);
    lv_obj_t *button=lv_button_create(lv_screen_active());
    lv_obj_set_pos(button,10,10);
    lv_obj_set_size(button,45,45);
    lv_obj_update_layout(button);
    lv_obj_add_event_cb(button,click,LV_EVENT_CLICKED,NULL);
    struct touch touch={.config={.int_gpio_num=GPIO_NUM_NC}};
    lv_indev_t *input=lvgl_port_add_touch(&(lvgl_port_touch_cfg_t){.disp=disp,.handle=&touch});
    assert(input);
    lv_tick_inc(LV_DEF_REFR_PERIOD-1);
    lvgl_port_touch_poll_if_due(input);
    assert(!samples);
    lv_tick_inc(1);

    /* A refresh callback that runs first would miss the final 5 ms of
     * contact. In the port task the due input poll runs before that callback. */
    short_press=true;
    release_at=lv_tick_get()+5;
    lv_timer_t *slow=lv_timer_create(delayed_refresh,1,NULL);
    lv_timer_ready(slow);
    lvgl_port_touch_poll_if_due(input);
    assert(samples==1 && lv_indev_get_state(input)==LV_INDEV_STATE_PRESSED);
    lv_timer_handler();
    assert(samples==1 && !clicks);
    lv_timer_delete(slow);

    lv_tick_inc(LV_DEF_REFR_PERIOD-8);
    lvgl_port_touch_poll_if_due(input);
    lv_timer_handler();
    assert(samples==2 && clicks==1);
    lv_timer_pause(lv_indev_get_read_timer(input));
    lv_tick_inc(LV_DEF_REFR_PERIOD);
    lvgl_port_touch_poll_if_due(input);
    assert(samples==2);
    lvgl_port_remove_touch(input);
    lv_display_delete(disp);
    lv_deinit();
    return 0;
}
''')
    exe = temp / "test"
    subprocess.run([
        "cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-DLV_CONF_SKIP",
        "-DLV_KCONFIG_IGNORE", "-I", str(temp), "-I", str(args.lvgl_dir.resolve()),
        "-I", str(port / "priv_include"), str(test),
        str(port / "src/lvgl9/esp_lvgl_port_touch.c"), str(args.lvgl_lib.resolve()),
        "-lm", "-o", str(exe),
    ], check=True)
    subprocess.run([str(exe)], check=True)
    print("PASS: due touch before a slow refresh, no duplicate read, one release click and paused timer respected")
