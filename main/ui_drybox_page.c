#include "ui_drybox_page.h"
#include "ui_text.h"
#include "ui_value_update.h"
#include "ui_page_layout_profile.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#include "ui_page_title.h"
#include "ui_theme.h"
#include "ui_widgets.h"
#include "ui_button.h"
#include "ui_status_banner.h"
#include "ui_page_geometry.h"
#include "ui_studio_layout.h"
#include "moonraker_config_controller.h"

/*
 * Theme A Drybox control surface.
 *
 * The public page structure intentionally retains the original field names
 * so the existing main.c adapter and live telemetry path remain unchanged.
 *
 * Field use in this design:
 *
 *   air_label       air-temperature value
 *   center_label    center-temperature value
 *   humidity_label  large humidity value
 *   target_label    large target-temperature value
 *   heater_label    heater state text
 *   fan_label       fan-speed value
 */

static ui_drybox_page_action_cb_t s_action_cb = NULL;
static ui_drybox_page_t *s_page_owner;
static uint32_t s_page_generation;
static void retire_page(ui_drybox_page_t *page);
static void watch_page_fields(void);
static void page_deleted(lv_event_t *event)
{
    ui_drybox_page_t *page=lv_event_get_user_data(event);
    if(page && lv_event_get_target_obj(event)==page->panel)retire_page(page);
}

static lv_obj_t *s_heater_dot = NULL;
static lv_obj_t *s_fan_dot = NULL;
static lv_obj_t *s_active_dot = NULL;
static lv_obj_t *s_program_status_label = NULL;

static lv_obj_t *s_humidity_condition_label = NULL;
static lv_obj_t *s_humidity_bar = NULL;
static lv_obj_t *s_studio_humidity_arc = NULL;
static lv_obj_t *s_heater_activity_bar = NULL;

typedef enum {
    DRYBOX_PROGRAM_NONE = 0,
    DRYBOX_PROGRAM_PLA,
    DRYBOX_PROGRAM_PETG,
    DRYBOX_PROGRAM_HOLD,
    DRYBOX_PROGRAM_RESUME,
    DRYBOX_PROGRAM_STOP,
    DRYBOX_PROGRAM_COUNT
} drybox_program_t;

static lv_obj_t *s_program_buttons[DRYBOX_PROGRAM_COUNT] = {0};

static lv_color_t drybox_program_accent(
    drybox_program_t program)
{
    switch (program) {
        case DRYBOX_PROGRAM_PLA:
            return UI_ACCENT_CYAN;

        case DRYBOX_PROGRAM_PETG:
            return UI_ACCENT_INFO;

        case DRYBOX_PROGRAM_HOLD:
            return UI_WARN;

        case DRYBOX_PROGRAM_RESUME:
            return UI_OK_BRIGHT;

        case DRYBOX_PROGRAM_STOP:
            return UI_DANGER_BRIGHT;

        case DRYBOX_PROGRAM_NONE:
        default:
            return UI_BORDER_SOFT;
    }
}

static void set_label_color(
    lv_obj_t *label,
    lv_color_t color);

static bool text_contains(
    const char *text,
    const char *needle)
{
    return text && needle && strstr(text, needle) != NULL;
}

static bool drybox_banner_is_offline(const char *banner)
{
    return !banner ||
           !banner[0] ||
           text_contains(banner, "OFFLINE") ||
           text_contains(banner, "UNAVAILABLE") ||
           text_contains(banner, "PRINTER FAULT") ||
           text_contains(banner, "WAITING FOR KLIPPER") ||
           text_contains(banner, "CHECKING") ||
           text_contains(banner, "DISCONNECTED") ||
           text_contains(banner, "NO CONNECTION") ||
           text_contains(banner, "NOT CONNECTED");
}

static const char *drybox_status_text(const char *banner)
{
    if (text_contains(banner, "PRINTER CHANGED")) return "Printer changed";
    if (text_contains(banner, "PRINTER FAULT")) return "Printer fault";
    if (text_contains(banner, "WAITING FOR KLIPPER")) return "Waiting for Klipper";
    if (text_contains(banner, "CHECKING")) return "Checking drybox";
    if (text_contains(banner, "UNAVAILABLE")) return "Not configured";
    if (drybox_banner_is_offline(banner)) return "Offline";
    if (text_contains(banner, "ACTIVE") ||
        text_contains(banner, "DRYING")) return "Drying";
    if (text_contains(banner, "HEATING")) return "Heating";
    if (text_contains(banner, "READY")) return "Ready";
    return "Monitoring";
}


static drybox_program_t drybox_program_from_state(
    ui_drybox_program_t program)
{
    switch (program) {
        case UI_DRYBOX_PROGRAM_PLA:
            return DRYBOX_PROGRAM_PLA;

        case UI_DRYBOX_PROGRAM_PETG:
            return DRYBOX_PROGRAM_PETG;

        case UI_DRYBOX_PROGRAM_HOLD:
            return DRYBOX_PROGRAM_HOLD;

        case UI_DRYBOX_PROGRAM_NONE:
        default:
            return DRYBOX_PROGRAM_NONE;
    }
}

static void set_program_button_state(
    drybox_program_t active_program,
    bool online)
{
    for (int i = DRYBOX_PROGRAM_PLA;
         i < DRYBOX_PROGRAM_COUNT;
         ++i) {
        lv_obj_t *button = s_program_buttons[i];

        if (!button) {
            continue;
        }

        if (online) {
            lv_obj_clear_state(button, LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(button, LV_STATE_DISABLED);
        }

        bool active =
            online &&
            active_program == (drybox_program_t)i;

        ui_value_set_border_color(
            button,
            active ? drybox_program_accent((drybox_program_t)i) : UI_BORDER_SOFT,
            0);

        ui_value_set_border_width(
            button,
            active
                ? ui_theme_accessible_border_width(3)
                : UI_BORDER_THIN,
            0);

        ui_value_set_bg_color(
            button,
            active ? UI_CONTROL_ALT : UI_BG_DEEP,
            0);

        ui_value_set_bg_opa(
            button,
            online
                ? LV_OPA_COVER
                : ui_theme_accessible_opacity(LV_OPA_50),
            0);
    }

    if (s_active_dot) {
        ui_value_set_bg_color(
            s_active_dot,
            online && active_program != DRYBOX_PROGRAM_NONE
                ? drybox_program_accent(active_program)
                : UI_TEXT_DIM,
            0);
    }

    if (s_program_status_label) {
        const char *status = "Ready";

        if (!online) {
            status = "Offline";
        } else {
            switch (active_program) {
                case DRYBOX_PROGRAM_PLA:
                    status = "PLA active";
                    break;

                case DRYBOX_PROGRAM_PETG:
                    status = "PETG active";
                    break;

                case DRYBOX_PROGRAM_HOLD:
                    status = "Holding";
                    break;

                case DRYBOX_PROGRAM_RESUME:
                    status = "Resuming";
                    break;

                case DRYBOX_PROGRAM_STOP:
                    status = "Ready";
                    break;

                case DRYBOX_PROGRAM_NONE:
                default:
                    status = "Ready";
                    break;
            }
        }

        ui_value_set_text(s_program_status_label, status);

        set_label_color(
            s_program_status_label,
            online ? UI_ACCENT_CYAN : UI_TEXT_DIM);
    }
}

static void set_humidity_presentation(float humidity)
{
    const char *condition = "Ideal";
    lv_color_t color = UI_ACCENT_CYAN;

    bool valid = isfinite(humidity) && humidity >= 0 && humidity <= 100;
    if (!valid) {
        condition = "No data";
        color = UI_TEXT_DIM;
    } else if (humidity < 10.0f) {
        condition = "Very dry";
        color = UI_ACCENT_INFO;
    } else if (humidity < 25.0f) {
        condition = "Ideal";
        color = UI_OK_BRIGHT;
    } else if (humidity < 40.0f) {
        condition = "Moderate";
        color = UI_WARN;
    } else {
        condition = "High";
        color = UI_DANGER_BRIGHT;
    }

    if (s_humidity_condition_label) {
        ui_value_set_text(
            s_humidity_condition_label,
            condition);

        set_label_color(
            s_humidity_condition_label,
            color);
    }

    if (s_humidity_bar) {
        int value = valid ? (int)humidity : 0;

        ui_value_set_bar(
            s_humidity_bar,
            value);

        ui_value_set_bg_color(
            s_humidity_bar,
            color,
            LV_PART_INDICATOR);
    }
}

static void set_label_color(
    lv_obj_t *label,
    lv_color_t color)
{
    if (!label) {
        return;
    }

    ui_value_set_color(label, color, 0);
}

static lv_obj_t *make_text(
    lv_obj_t *parent,
    const char *text,
    const lv_font_t *font,
    lv_color_t color)
{
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(label, text ? text : ui_text(""));
    ui_apply_custom_label_style(label, font, color);

    return label;
}

static lv_obj_t *make_indicator_dot(
    lv_obj_t *parent,
    int x,
    int y,
    lv_color_t color)
{
    lv_obj_t *dot = lv_obj_create(parent);

    lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(dot, 18, 18);
    lv_obj_set_pos(dot, x, y);
    ui_apply_surface_role(dot, UI_SURFACE_INDICATOR);
    lv_obj_set_style_bg_color(dot, color, 0);

    return dot;
}

static lv_obj_t *make_panel(
    lv_obj_t *parent,
    int x,
    int y,
    int width,
    int height)
{
    return ui_create_operator_card(
        parent,
        x,
        y,
        width,
        height);
}

static void make_divider(
    lv_obj_t *parent,
    int x,
    int y,
    int width)
{
    ui_create_operator_card_divider(
        parent,
        x,
        y,
        width);
}

static void drybox_button_event_cb(lv_event_t *event)
{
    if (!event || lv_event_get_code(event) != LV_EVENT_CLICKED || !s_page_owner ||
        !s_page_owner->panel || s_page_generation != moonraker_config_generation() || !s_action_cb) return;
    static const char *const commands[] = {"DRY_PLA","DRY_PETG","DRY_HOLD","DRY_RESUME","DRY_STOP"};
    for (size_t i=0;i<5;++i) {
        lv_obj_t *button=s_program_buttons[i+1];
        if (button && lv_event_get_target_obj(event)==button &&
            lv_event_get_current_target_obj(event)==button && !lv_obj_has_state(button,LV_STATE_DISABLED)) {
            s_action_cb(commands[i],event);return;
        }
    }
}

static lv_obj_t *make_program_button(
    lv_obj_t *parent,
    const char *symbol,
    const char *text,
    const char *command,
    int x,
    int width,
    lv_color_t accent)
{
    lv_obj_t *button =
        ui_button_create_icon(
            parent,
            UI_BUTTON_OUTLINED,
            symbol,
            text,
            accent,
            UI_BUTTON_ICON_VERTICAL);

    if (!button) {
        return NULL;
    }

    lv_obj_set_size(
        button,
        width,
        88);

    lv_obj_set_pos(
        button,
        x,
        45);

    lv_obj_add_event_cb(
        button,
        drybox_button_event_cb,
        LV_EVENT_CLICKED,
        (void *)command);

    return button;
}

static void build_environment_panel(
    ui_drybox_page_t *page)
{
    const ui_dashboard_rect_t *rect =
        &ui_page_layout_profile_current()->drybox.environment;

    lv_obj_t *panel =
        make_panel(page->panel,
                   rect->x,
                   rect->y,
                   rect->width,
                   rect->height);

    ui_create_operator_card_heading(
        panel,
        "Environment",
        22,
        18);

    page->humidity_label = make_text(
        panel,
        "--.-",
        UI_FONT_PERCENT,
        UI_ACCENT_CYAN);

    lv_obj_set_width(page->humidity_label, 230);
    lv_obj_set_style_text_align(
        page->humidity_label,
        LV_TEXT_ALIGN_CENTER,
        0);
    lv_obj_set_pos(page->humidity_label, 78, 42);

    lv_obj_t *unit = make_text(
        panel,
        "% RH",
        UI_FONT_CAPTION,
        UI_ACCENT_CYAN);

    /* Unit and condition share a caption row below the numeric value. */
    lv_obj_set_pos(unit,100,105);

    s_humidity_condition_label = make_text(
        panel,
        "Ideal",
        UI_FONT_CAPTION,
        UI_OK_BRIGHT);

    lv_obj_set_width(
        s_humidity_condition_label,
        120);

    lv_obj_set_style_text_align(
        s_humidity_condition_label,
        LV_TEXT_ALIGN_CENTER,
        0);

    lv_obj_set_pos(
        s_humidity_condition_label,
        160,
        105);

    s_humidity_bar = lv_bar_create(panel);
    lv_obj_set_size(s_humidity_bar, 300, 7);
    lv_obj_set_pos(s_humidity_bar, 42, 130);
    lv_bar_set_range(s_humidity_bar, 0, 100);
    lv_bar_set_value(s_humidity_bar, 0, LV_ANIM_OFF);
    ui_apply_progress_bar_style(s_humidity_bar);

    make_divider(panel, 20, 145, 345);

    lv_obj_t *air_title = make_text(
        panel,
        "Air temp",
        UI_FONT_BODY,
        UI_TEXT);

    lv_obj_set_pos(air_title, 22, 161);

    page->air_label = make_text(
        panel,
        "--.- C",
        UI_FONT_VALUE_SMALL,
        UI_TEXT_BRIGHT);

    lv_obj_set_width(page->air_label, 145);
    lv_obj_set_style_text_align(
        page->air_label,
        LV_TEXT_ALIGN_RIGHT,
        0);
    lv_obj_set_pos(page->air_label, 215, 157);

    make_divider(panel, 20, 194, 345);

    lv_obj_t *center_title = make_text(
        panel,
        "Center temp",
        UI_FONT_BODY,
        UI_TEXT);

    lv_obj_set_pos(center_title, 22, 201);

    page->center_label = make_text(
        panel,
        "--.- C",
        UI_FONT_VALUE_SMALL,
        UI_TEXT_BRIGHT);

    lv_obj_set_width(page->center_label, 145);
    lv_obj_set_style_text_align(
        page->center_label,
        LV_TEXT_ALIGN_RIGHT,
        0);
    lv_obj_set_pos(page->center_label, 215, 197);
}

static void build_system_panel(
    ui_drybox_page_t *page)
{
    const ui_dashboard_rect_t *rect =
        &ui_page_layout_profile_current()->drybox.drying_system;

    lv_obj_t *panel =
        make_panel(page->panel,
                   rect->x,
                   rect->y,
                   rect->width,
                   rect->height);

    ui_create_operator_card_heading(
        panel,
        "Drying system",
        22,
        18);

    page->target_label = make_text(
        panel,
        "-- C",
        UI_FONT_PERCENT,
        UI_WARN);

    lv_obj_set_width(page->target_label, 250);
    lv_obj_set_style_text_align(
        page->target_label,
        LV_TEXT_ALIGN_CENTER,
        0);
    lv_obj_set_pos(page->target_label, 72, 39);

    lv_obj_t *target_caption = make_text(
        panel,
        "Target temperature",
        UI_FONT_CAPTION,
        UI_TEXT_DIM);

    lv_obj_set_width(target_caption, 250);
    lv_obj_set_style_text_align(
        target_caption,
        LV_TEXT_ALIGN_CENTER,
        0);
    lv_obj_set_pos(target_caption, 72, 97);

    make_divider(panel, 20, 137, 355);

    s_heater_dot = make_indicator_dot(
        panel,
        24,
        157,
        UI_TEXT_DIM);

    lv_obj_t *heater_title = make_text(
        panel,
        "Heater",
        UI_FONT_BODY_LARGE,
        UI_TEXT);

    lv_obj_set_pos(heater_title, 56, 153);

    page->heater_label = make_text(
        panel,
        "OFF",
        UI_FONT_VALUE_SMALL,
        UI_TEXT_DIM);

    lv_obj_set_width(page->heater_label, 110);
    lv_obj_set_style_text_align(
        page->heater_label,
        LV_TEXT_ALIGN_RIGHT,
        0);
    lv_obj_set_pos(page->heater_label, 255, 151);

    s_heater_activity_bar = lv_bar_create(panel);
    lv_obj_set_size(s_heater_activity_bar, 110, 6);
    lv_obj_set_pos(s_heater_activity_bar, 255, 179);
    lv_bar_set_range(s_heater_activity_bar, 0, 100);
    lv_bar_set_value(
        s_heater_activity_bar,
        0,
        LV_ANIM_OFF);
    ui_apply_progress_bar_style(s_heater_activity_bar);

    lv_obj_set_style_bg_color(
        s_heater_activity_bar,
        UI_OK_BRIGHT,
        LV_PART_INDICATOR);

    make_divider(panel, 20, 190, 355);

    s_fan_dot = make_indicator_dot(
        panel,
        24,
        201,
        UI_TEXT_DIM);

    lv_obj_t *fan_title = make_text(
        panel,
        "Fan",
        UI_FONT_BODY_LARGE,
        UI_TEXT);

    lv_obj_set_pos(fan_title, 56, 197);

    page->fan_label = make_text(
        panel,
        "0 %",
        UI_FONT_VALUE_SMALL,
        UI_ACCENT_INFO);

    lv_obj_set_width(page->fan_label, 110);
    lv_obj_set_style_text_align(
        page->fan_label,
        LV_TEXT_ALIGN_RIGHT,
        0);
    lv_obj_set_pos(page->fan_label, 255, 195);
}

static void build_program_panel(
    ui_drybox_page_t *page)
{
    const ui_dashboard_rect_t *rect =
        &ui_page_layout_profile_current()->drybox.material_program;

    lv_obj_t *panel =
        make_panel(page->panel,
                   rect->x,
                   rect->y,
                   rect->width,
                   rect->height);

    lv_obj_t *heading = make_text(
        panel,
        "Material program",
        UI_FONT_BODY_LARGE,
        UI_TEXT_DIM);

    lv_obj_set_pos(heading, 18, 14);

    s_program_status_label = make_text(
        panel,
        "ACTIVE",
        UI_FONT_BODY,
        UI_ACCENT_CYAN);

    lv_obj_set_width(
        s_program_status_label,
        150);

    lv_label_set_long_mode(
        s_program_status_label,
        LV_LABEL_LONG_CLIP);

    lv_obj_set_style_text_align(
        s_program_status_label,
        LV_TEXT_ALIGN_RIGHT,
        0);

    lv_obj_set_pos(
        s_program_status_label,
        602,
        15);

    s_active_dot = make_indicator_dot(
        panel,
        760,
        16,
        UI_ACCENT_CYAN);

    s_program_buttons[DRYBOX_PROGRAM_PLA] =
        make_program_button(
        panel,
        LV_SYMBOL_PLAY,
        "PLA",
        "DRY_PLA",
        18,
        140,
        UI_ACCENT_CYAN);

    s_program_buttons[DRYBOX_PROGRAM_PETG] =
        make_program_button(
        panel,
        LV_SYMBOL_PLAY,
        "PETG",
        "DRY_PETG",
        174,
        140,
        UI_ACCENT_INFO);

    s_program_buttons[DRYBOX_PROGRAM_HOLD] =
        make_program_button(
        panel,
        LV_SYMBOL_PAUSE,
        "Hold",
        "DRY_HOLD",
        330,
        140,
        UI_WARN);

    s_program_buttons[DRYBOX_PROGRAM_RESUME] =
        make_program_button(
        panel,
        LV_SYMBOL_PLAY,
        "Resume",
        "DRY_RESUME",
        486,
        140,
        UI_OK_BRIGHT);

    s_program_buttons[DRYBOX_PROGRAM_STOP] =
        make_program_button(
        panel,
        LV_SYMBOL_STOP,
        "Stop",
        "DRY_STOP",
        642,
        140,
        UI_DANGER_BRIGHT);
}

static void studio_drybox_create(ui_drybox_page_t *page)
{
    lv_obj_t *p=page->panel;
    lv_obj_t *banner=studio_plane(p,0,0,976,64);
    studio_text(banner,"Drybox",0,0,640,UI_FONT_TITLE,UI_TEXT);
    page->banner_label=studio_text(banner,"Ready",716,0,260,UI_FONT_TITLE,UI_TEXT_DIM);
    lv_obj_set_style_text_align(page->banner_label,LV_TEXT_ALIGN_RIGHT,0);
    studio_text(p,"Air",0,82,260,UI_FONT_BODY,UI_TEXT_DIM);
    page->air_label=studio_text(p,"-- C",0,114,260,&ui_studio_font_48,UI_TEXT);
    studio_rule(p,0,196,260,1);
    studio_text(p,"Center",0,222,260,UI_FONT_BODY,UI_TEXT_DIM);
    page->center_label=studio_text(p,"-- C",0,254,260,&ui_studio_font_48,UI_TEXT);
    s_studio_humidity_arc=lv_arc_create(p);
    lv_obj_set_pos(s_studio_humidity_arc,316,44);lv_obj_set_size(s_studio_humidity_arc,320,320);
    lv_arc_set_range(s_studio_humidity_arc,0,100);lv_arc_set_value(s_studio_humidity_arc,0);
    lv_arc_set_bg_angles(s_studio_humidity_arc,135,405);lv_arc_set_rotation(s_studio_humidity_arc,0);
    lv_obj_set_style_arc_width(s_studio_humidity_arc,16,LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_studio_humidity_arc,16,LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_studio_humidity_arc,UI_BORDER,LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_studio_humidity_arc,UI_OK_BRIGHT,LV_PART_INDICATOR);
    lv_obj_remove_style(s_studio_humidity_arc,NULL,LV_PART_KNOB);
    lv_obj_clear_flag(s_studio_humidity_arc,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    page->humidity_label=studio_text(p,"--",354,118,244,&ui_studio_font_96,UI_TEXT);
    lv_obj_set_style_text_align(page->humidity_label,LV_TEXT_ALIGN_CENTER,0);
    studio_text(p,"% RH",438,232,112,UI_FONT_TITLE,UI_TEXT_DIM);
    s_humidity_condition_label=studio_text(p,"No data",396,282,180,UI_FONT_CAPTION,UI_OK_BRIGHT);
    lv_obj_set_style_text_align(s_humidity_condition_label,LV_TEXT_ALIGN_CENTER,0);
    studio_text(p,"Target temperature",716,76,260,UI_FONT_BODY,UI_TEXT_DIM);
    page->target_label=studio_text(p,"-- C",716,110,260,&ui_studio_font_48,UI_TEXT);
    studio_rule(p,716,196,260,1);
    studio_text(p,"Heater",716,222,126,UI_FONT_BODY,UI_TEXT_DIM);
    studio_text(p,"Fan",856,222,120,UI_FONT_BODY,UI_TEXT_DIM);
    page->heater_label=studio_text(p,"--",716,260,126,UI_FONT_VALUE_SMALL,UI_TEXT);
    page->fan_label=studio_text(p,"--%",856,260,120,UI_FONT_VALUE_SMALL,UI_TEXT);
    s_program_status_label=studio_text(p,"No program",0,330,280,UI_FONT_BODY,UI_TEXT_DIM);
    studio_rule(p,0,358,976,1);
    const char *names[]={"PLA","PETG","Hold","Resume","Stop"};
    const char *cmds[]={"DRY_PLA","DRY_PETG","DRY_HOLD","DRY_RESUME","DRY_STOP"};
    for(int i=0;i<5;i++)s_program_buttons[i+1]=studio_action(p,names[i],i*196,372,192,52,drybox_button_event_cb,(void*)cmds[i]);
}

bool ui_drybox_page_create(
    ui_drybox_page_t *page,
    ui_drybox_page_action_cb_t action_cb,
    ui_drybox_page_banner_text_cb_t banner_text_cb)
{
    if (!page || !action_cb || !banner_text_cb) {
        return false;
    }

    if (page->panel) {
        lv_obj_move_foreground(page->panel);
        return true;
    }

    s_action_cb = action_cb;
    s_page_owner = page;
    s_page_generation = moonraker_config_generation();

    page->panel = lv_obj_create(lv_screen_active());

    if (!page->panel) {
        return false;
    }

    lv_obj_add_event_cb(page->panel,page_deleted,LV_EVENT_DELETE,page);
    lv_obj_set_size(page->panel,
                    UI_PAGE_ROOT_WIDTH,
                    UI_PAGE_ROOT_HEIGHT);
    lv_obj_set_pos(page->panel,
                   UI_PAGE_ROOT_X,
                   UI_PAGE_ROOT_Y);
    lv_obj_clear_flag(
        page->panel,
        LV_OBJ_FLAG_SCROLLABLE);

    ui_apply_root_style(page->panel);
    if (ui_theme_is_studio()) { studio_drybox_create(page); watch_page_fields(); return true; }

    const ui_drybox_layout_profile_t *layout =
        &ui_page_layout_profile_current()->drybox;

    ui_page_title_create(
        page->panel,
        "Drybox",
        layout->subtitle);

    /*
     * Drybox uses the shared Operator banner shell.
     * READY defaults to blue.
     */
    lv_obj_t *banner =
        ui_status_banner_create(
            page->panel,
            UI_STATUS_BAR_X,
            UI_STATUS_BAR_Y,
            UI_STATUS_BAR_WIDTH,
            UI_STATUS_BAR_HEIGHT);

    if (!banner) {
        return false;
    }

    ui_status_banner_set_simple(
        banner,
        drybox_status_text(banner_text_cb()),
        "Filament conditioning");

    page->banner_label =
        ui_status_banner_state_label(banner);

    build_environment_panel(page);
    build_system_panel(page);
    build_program_panel(page);

    watch_page_fields();
    return true;
}

void ui_drybox_page_refresh(
    const ui_drybox_page_t *page,
    const ui_drybox_page_state_t *state)
{
    if (!page || page != s_page_owner || !page->panel || !state) {
        return;
    }

    char buffer[48];

    const char *banner =
        state->banner_text
            ? state->banner_text
            : "DRYBOX";

    bool online = !drybox_banner_is_offline(banner);
    if (s_studio_humidity_arc) {
        int humidity=online ? (int)state->humidity : 0;
        if(humidity<0)humidity=0;
        if(humidity>100)humidity=100;
        lv_arc_set_value(s_studio_humidity_arc,humidity);
    }

    drybox_program_t active_program =
        online
            ? drybox_program_from_state(
                  state->active_program)
            : DRYBOX_PROGRAM_NONE;

    if (page->banner_label) {
        lv_obj_t *banner_box =
            lv_obj_get_parent(page->banner_label);

        const char *display_text = banner;

        /*
         * ERROR / OFFLINE       = red
         * ACTIVE / DRYING       = green
         * HEATING               = amber
         * READY                 = blue
         *
         * ACTIVE takes priority over heater_on so an active drying
         * program remains green while its heater is operating.
         */
        ui_status_kind_t banner_kind =
            UI_STATUS_INFO;

        if (!online) {
            banner_kind = text_contains(banner, "OFFLINE") ||
                text_contains(banner, "DISCONNECTED") || text_contains(banner, "FAULT")
                ? UI_STATUS_DANGER : UI_STATUS_NEUTRAL;
        } else if (text_contains(banner, "ACTIVE") ||
                   text_contains(banner, "DRYING")) {
            banner_kind = UI_STATUS_OK;
        } else if (state->heater_on ||
                   text_contains(banner, "HEATING")) {
            banner_kind = UI_STATUS_WARNING;
        } else if (text_contains(banner, "READY")) {
            banner_kind = UI_STATUS_INFO;
        }

        if (ui_theme_is_studio()) {
            ui_value_set_text(page->banner_label,drybox_status_text(display_text));
            ui_value_set_color(page->banner_label,ui_status_color(banner_kind),0);
        } else if (banner_box) {
            ui_status_banner_set_simple_kind(
                banner_box,
                drybox_status_text(display_text),
                "Filament conditioning",
                banner_kind);
            if(ui_theme_is_studio()) {
                lv_obj_set_style_bg_opa(banner_box,LV_OPA_TRANSP,0);
                lv_obj_set_style_border_width(banner_box,0,0);
            }
        }
    }

    set_program_button_state(
        active_program,
        online);

    if (!online) {
        if (page->humidity_label) {
            ui_value_set_text(
                page->humidity_label,
                ui_text("--.-"));

            set_label_color(
                page->humidity_label,
                UI_TEXT_DIM);
        }

        if (s_humidity_condition_label) {
            ui_value_set_text(
                s_humidity_condition_label,
                ui_text("No data"));

            set_label_color(
                s_humidity_condition_label,
                UI_TEXT_DIM);
        }

        if (s_humidity_bar) {
            ui_value_set_bar(
                s_humidity_bar,
                0);
        }

        if (page->air_label) {
            ui_value_set_text(page->air_label, ui_text("--.- C"));
        }

        if (page->center_label) {
            ui_value_set_text(page->center_label, ui_text("--.- C"));
        }

        if (page->target_label) {
            ui_value_set_text(page->target_label, ui_text("-- C"));
            set_label_color(page->target_label, UI_TEXT_DIM);
        }

        if (page->heater_label) {
            ui_value_set_text(page->heater_label, ui_text("Unavailable"));
            set_label_color(page->heater_label, UI_TEXT_DIM);
        }

        if (page->fan_label) {
            ui_value_set_text(page->fan_label, "-- %");
            set_label_color(page->fan_label, UI_TEXT_DIM);
        }

        if (s_heater_dot) {
            ui_value_set_bg_color(
                s_heater_dot,
                UI_TEXT_DIM,
                0);
        }

        if (s_fan_dot) {
            ui_value_set_bg_color(
                s_fan_dot,
                UI_TEXT_DIM,
                0);
        }

        if (s_heater_activity_bar) {
            ui_value_set_bar(
                s_heater_activity_bar,
                0);
        }

        return;
    }

    bool humidity_valid = isfinite(state->humidity) && state->humidity >= 0 && state->humidity <= 100;
    if (page->humidity_label) {
        snprintf(
            buffer,
            sizeof(buffer),
            "%.1f",
            state->humidity);

        ui_value_set_text(
            page->humidity_label,
            humidity_valid ? buffer : "--.-");
        if(ui_theme_is_studio()) {
            lv_obj_set_style_text_font(page->humidity_label, state->humidity>=100 ? &ui_studio_font_64 : &ui_studio_font_96,0);
        }
        set_label_color(page->humidity_label, humidity_valid ? UI_ACCENT_CYAN : UI_TEXT_DIM);
    }

    set_humidity_presentation(state->humidity);

    if (page->air_label) {
        bool valid = isfinite(state->air_temp) && state->air_temp >= -273.15;
        snprintf(
            buffer,
            sizeof(buffer),
            "%.1f C",
            state->air_temp);

        ui_value_set_text(
            page->air_label,
            valid ? buffer : "--.- C");

        set_label_color(
            page->air_label,
            valid ? UI_TEXT_BRIGHT : UI_TEXT_DIM);
    }

    if (page->center_label) {
        bool valid = isfinite(state->center_temp) && state->center_temp >= -273.15;
        snprintf(
            buffer,
            sizeof(buffer),
            "%.1f C",
            state->center_temp);

        ui_value_set_text(
            page->center_label,
            valid ? buffer : "--.- C");

        set_label_color(
            page->center_label,
            valid ? UI_TEXT_BRIGHT : UI_TEXT_DIM);
    }

    bool target_valid = isfinite(state->heater_target) && state->heater_target >= 0;
    if (page->target_label) {
        snprintf(
            buffer,
            sizeof(buffer),
            "%.0f C",
            state->heater_target);

        ui_value_set_text(
            page->target_label,
            target_valid ? buffer : "-- C");

        set_label_color(
            page->target_label,
            target_valid && state->heater_target > 0.0f
                ? UI_WARN
                : UI_TEXT_DIM);
    }

    if (page->heater_label) {
        ui_value_set_text(
            page->heater_label,
            state->heater_on ? ui_text("Heating") : ui_text(target_valid ? "Off" : "Unavailable"));

        set_label_color(
            page->heater_label,
            state->heater_on
                ? UI_OK_BRIGHT
                : UI_TEXT_DIM);
    }

    if (s_heater_dot) {
        ui_value_set_bg_color(
            s_heater_dot,
            state->heater_on
                ? UI_OK_BRIGHT
                : UI_TEXT_DIM,
            0);
    }

    if (s_heater_activity_bar) {
        ui_value_set_bar(
            s_heater_activity_bar,
            state->heater_on ? 100 : 0);
    }

    bool fan_valid = isfinite(state->fan_speed) && state->fan_speed >= 0 && state->fan_speed <= 100;
    if (page->fan_label) {
        snprintf(
            buffer,
            sizeof(buffer),
            "%.0f %%",
            state->fan_speed);

        ui_value_set_text(
            page->fan_label,
            fan_valid ? buffer : "-- %");

        set_label_color(
            page->fan_label,
            fan_valid && state->fan_speed > 0.0f
                ? UI_ACCENT_INFO
                : UI_TEXT_DIM);
    }

    if (s_fan_dot) {
        ui_value_set_bg_color(
            s_fan_dot,
            fan_valid && state->fan_speed > 0.0f
                ? UI_ACCENT_INFO
                : UI_TEXT_DIM,
            0);
    }
}

static void retire_page(ui_drybox_page_t *page)
{
    if (!page) return;
    bool owns = page == s_page_owner;
    page->panel = NULL;
    page->banner_label = NULL;
    page->air_label = NULL;
    page->center_label = NULL;
    page->humidity_label = NULL;
    page->target_label = NULL;
    page->heater_label = NULL;
    page->fan_label = NULL;

    if (!owns) return;
    s_page_owner = NULL;
    s_heater_dot = NULL;
    s_fan_dot = NULL;
    s_active_dot = NULL;
    s_program_status_label = NULL;
    s_humidity_condition_label = NULL;
    s_humidity_bar = NULL;
    s_studio_humidity_arc = NULL;
    s_heater_activity_bar = NULL;

    for (int i = 0; i < DRYBOX_PROGRAM_COUNT; ++i) {
        s_program_buttons[i] = NULL;
    }

    s_action_cb = NULL;
}
void ui_drybox_page_cleanup(ui_drybox_page_t *page)
{
    if (!page) return;
    lv_obj_t *panel=page->panel;
    retire_page(page);
    if (panel) lv_obj_delete(panel);
}
static void page_field_deleted(lv_event_t *event)
{
    if (!s_page_owner) return;
    lv_obj_t *target=lv_event_get_target_obj(event);
    lv_obj_t **refs[]={&s_page_owner->banner_label,&s_page_owner->air_label,&s_page_owner->center_label,
        &s_page_owner->humidity_label,&s_page_owner->target_label,&s_page_owner->heater_label,&s_page_owner->fan_label,
        &s_heater_dot,&s_fan_dot,&s_active_dot,&s_program_status_label,&s_humidity_condition_label,
        &s_humidity_bar,&s_studio_humidity_arc,&s_heater_activity_bar};
    for(size_t i=0;i<sizeof(refs)/sizeof(refs[0]);i++)if(*refs[i]==target)*refs[i]=NULL;
    for(size_t i=0;i<DRYBOX_PROGRAM_COUNT;i++)if(s_program_buttons[i]==target)s_program_buttons[i]=NULL;
}
static void watch_page_fields(void)
{
    lv_obj_t *refs[]={s_page_owner->banner_label,s_page_owner->air_label,s_page_owner->center_label,
        s_page_owner->humidity_label,s_page_owner->target_label,s_page_owner->heater_label,s_page_owner->fan_label,
        s_heater_dot,s_fan_dot,s_active_dot,s_program_status_label,s_humidity_condition_label,
        s_humidity_bar,s_studio_humidity_arc,s_heater_activity_bar};
    for(size_t i=0;i<sizeof(refs)/sizeof(refs[0]);i++)if(refs[i])lv_obj_add_event_cb(refs[i],page_field_deleted,LV_EVENT_DELETE,NULL);
    for(size_t i=0;i<DRYBOX_PROGRAM_COUNT;i++)if(s_program_buttons[i])lv_obj_add_event_cb(s_program_buttons[i],page_field_deleted,LV_EVENT_DELETE,NULL);
}
