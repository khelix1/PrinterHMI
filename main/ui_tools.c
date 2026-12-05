#include "case_lighting.h"
#include "moonraker_config_controller.h"
#include "esp_timer.h"
#include "ui_tools.h"
#include "printer_connection_policy.h"
#include "ui_value_update.h"

#include <stdint.h>

#include "lvgl.h"
#include "ui_theme.h"
#include "ui_page_geometry.h"
#include "ui_page_title.h"
#include "ui_button.h"
#include "ui_widgets.h"
#include "ui_shell.h"
#include "ui_responsive_layout.h"
#include "ui_studio_layout.h"

static void lighting_layout(void);
static ui_tools_open_cb_t s_lighting_callback;
static lv_obj_t *s_lighting_button;
static bool s_opening;
static uint32_t s_page_epoch;
static void open_destination(ui_tools_open_cb_t callback)
{
    if (!callback || s_opening) return;
    s_opening = true;
    callback();
    s_opening = false;
}

static bool lighting_detected(void)
{
    uint32_t owner=moonraker_config_generation();
    case_lighting_snapshot_t light;
    case_lighting_snapshot(&light,esp_timer_get_time());
    return owner==moonraker_config_generation() && light.generation==owner &&
        light.discovered && light.available;
}
static void lighting_visibility_refresh(void)
{
    if(!s_lighting_button)return;
    uint32_t epoch = s_page_epoch;
    bool visible = s_lighting_callback && lighting_detected();
    if (epoch != s_page_epoch || !s_lighting_button) return;
    bool hidden = lv_obj_has_flag(s_lighting_button, LV_OBJ_FLAG_HIDDEN);
    if (hidden != visible) return;
    if(visible)
        lv_obj_remove_flag(s_lighting_button,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_lighting_button,LV_OBJ_FLAG_HIDDEN);
    lighting_layout();
}
static void lighting_deleted(lv_event_t *event)
{
    if(lv_event_get_target_obj(event)==s_lighting_button)s_lighting_button=NULL;
}
static void lighting_cb(lv_event_t *event)
{
    uint32_t epoch = s_page_epoch;
    if(lv_event_get_code(event)==LV_EVENT_CLICKED &&
       lv_event_get_target_obj(event)==s_lighting_button &&
       lv_event_get_current_target_obj(event)==s_lighting_button && s_lighting_callback &&
       !lv_obj_has_state(s_lighting_button,LV_STATE_DISABLED) &&
       !lv_obj_has_flag(s_lighting_button,LV_OBJ_FLAG_HIDDEN) && lighting_detected() && epoch==s_page_epoch && s_lighting_button)
        open_destination(s_lighting_callback);
}
void ui_tools_set_lighting_callback(ui_tools_open_cb_t callback){s_lighting_callback=callback;}
static void lighting_button_create(lv_obj_t *parent)
{
    if(!s_lighting_callback)return;
    s_lighting_button=ui_button_create(parent,UI_BUTTON_OUTLINED,"Lighting");
    lv_obj_add_flag(s_lighting_button,LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(s_lighting_button,156,48);
    lv_obj_align(s_lighting_button,LV_ALIGN_TOP_RIGHT,-20,8);
    lv_obj_add_event_cb(s_lighting_button,lighting_cb,LV_EVENT_CLICKED,NULL);
    lv_obj_add_event_cb(s_lighting_button,lighting_deleted,LV_EVENT_DELETE,NULL);
}

static lv_obj_t *s_root;
static lv_obj_t *s_tiles;
static lv_obj_t *s_banner;
static lv_obj_t *s_center_rule;
/* Studio has a plain heading. Operator places this action inside its banner,
 * leaving a reserved column so enlarged labels cannot run beneath the button. */
static void lighting_layout(void)
{
    if(!s_lighting_button)return;
    if(ui_theme_is_studio()){
        lv_obj_align(s_lighting_button,LV_ALIGN_TOP_RIGHT,-20,8);
        return;
    }
    if(!s_banner)return;
    lv_obj_align_to(s_lighting_button,s_banner,LV_ALIGN_RIGHT_MID,-20,0);
    int32_t width=lv_obj_get_width(s_banner)-40;
    if(!lv_obj_has_flag(s_lighting_button,LV_OBJ_FLAG_HIDDEN))
        width-=lv_obj_get_width(s_lighting_button)+20;
    if(width<1)width=1;
    for(unsigned i=0;i<lv_obj_get_child_count(s_banner);i++){
        lv_obj_t *label=lv_obj_get_child(s_banner,i);
        if(lv_obj_has_class(label,&lv_label_class))lv_obj_set_width(label,width);
    }
}

static lv_obj_t *s_body_labels[4];
static lv_timer_t *s_connection_timer;
static void tools_field_deleted(lv_event_t *event)
{
    lv_obj_t **field = lv_event_get_user_data(event);
    if (lv_event_get_target_obj(event) == *field) *field = NULL;
}
static void watch_field(lv_obj_t **field)
{
    lv_obj_add_event_cb(*field, tools_field_deleted, LV_EVENT_DELETE, field);
}

static const char *const s_descriptions[]={"Tune and validate your printer.","Probe and visualize the bed surface.","Inspect devices and live readings.","Run available printer macros."};
static void tools_connection_refresh(lv_timer_t *timer)
{
    if(!s_root || (timer && timer!=s_connection_timer))return;
    uint32_t epoch = s_page_epoch;
    lighting_visibility_refresh();
    moonraker_state_t state;moonraker_state_snapshot(&state);
    for(unsigned i=0;i<4 && epoch==s_page_epoch;i++) {
        const char *reason=!s_connection_timer?"Live status unavailable. Reopen Tools.":
            i<2?printer_idle_reason(&state):printer_connection_reason(&state);
        ui_value_set_text(s_body_labels[i],reason[0]?reason:s_descriptions[i]);
    }
}
static ui_tools_open_cb_t s_callbacks[4];

static void tools_deleted(lv_event_t *event){
    if(lv_event_get_target_obj(event)!=s_root)return;
    ++s_page_epoch;
    if(s_connection_timer)lv_timer_delete(s_connection_timer);
    s_connection_timer=NULL;s_lighting_button=NULL;s_root=NULL;s_tiles=NULL;s_center_rule=NULL;s_banner=NULL;
    for(unsigned i=0;i<4;i++)s_body_labels[i]=NULL;
}

static void tile_cb(lv_event_t *event)
{
    int index = (int)(intptr_t)lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_target_obj(event);
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || index < 0 || index >= 4 ||
        target != lv_event_get_current_target_obj(event) || !s_tiles ||
        lv_obj_get_parent(target) != s_tiles || !s_body_labels[index] ||
        lv_obj_get_parent(s_body_labels[index]) != target ||
        lv_obj_has_state(target, LV_STATE_DISABLED) || lv_obj_has_flag(target, LV_OBJ_FLAG_HIDDEN)) return;
    open_destination(s_callbacks[index]);
}

static void add_tile(const char *icon, lv_color_t icon_color,
                     const char *title, const char *body,
                     int index)
{
    lv_obj_t *button = ui_button_create_empty(s_tiles, UI_BUTTON_OUTLINED);
    static const int32_t columns[] = {40, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const int32_t rows[] = {LV_GRID_CONTENT, LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_size(button, lv_pct(48), LV_SIZE_CONTENT);
    lv_obj_set_style_min_height(button, 156, 0);
    lv_obj_set_style_pad_all(button, UI_PAD_POPUP, 0);
    lv_obj_set_style_pad_column(button, UI_GAP_CARD, 0);
    lv_obj_set_style_pad_row(button, UI_GAP_ROW, 0);
    /* Flat entry sections retain the familiar two-by-two arrangement. */
    if(ui_theme_is_studio())ui_apply_flat_entry(button);
    else ui_apply_card_style(button);
    lv_obj_set_grid_dsc_array(button, columns, rows);
    lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    if (ui_theme_is_studio()) {
        lv_obj_set_style_min_height(button, 168, 0);
        lv_obj_set_style_pad_all(button, 16, 0);
        lv_obj_set_style_pad_column(button, 16, 0);
        lv_obj_set_style_pad_row(button, 8, 0);
    }

    lv_obj_t *icon_label = lv_label_create(button);
    lv_label_set_text(icon_label, icon);
    ui_apply_text_title(icon_label);
    lv_obj_set_style_text_font(icon_label, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_color(icon_label, icon_color, 0);
    lv_obj_set_grid_cell(icon_label, LV_GRID_ALIGN_CENTER, 0, 1, LV_GRID_ALIGN_START, 0, 2);

    lv_obj_t *title_label = lv_label_create(button);
    lv_label_set_text(title_label, title);
    ui_apply_text_title(title_label);
    ui_apply_label_bright(title_label);
    lv_label_set_long_mode(title_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_grid_cell(title_label, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_START, 0, 1);

    lv_obj_t *body_label = lv_label_create(button);
    s_body_labels[index]=body_label;
    watch_field(&s_body_labels[index]);
    lv_label_set_text(body_label, body);
    ui_apply_text_body(body_label);

    lv_label_set_long_mode(body_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_grid_cell(body_label, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_START, 1, 1);

    lv_obj_add_event_cb(button, tile_cb, LV_EVENT_CLICKED,
                        (void *)(intptr_t)index);
}

void ui_tools_set_callbacks(ui_tools_open_cb_t calibration,
                            ui_tools_open_cb_t mesh,
                            ui_tools_open_cb_t devices,
                            ui_tools_open_cb_t macros)
{
    s_callbacks[0] = calibration;
    s_callbacks[1] = mesh;
    s_callbacks[2] = devices;
    s_callbacks[3] = macros;
}

static void tools_rule_update(lv_event_t *event)
{
    (void)event;
    if(!s_root || !s_tiles || !s_center_rule || lv_obj_get_child_count(s_tiles)<2)return;
    lv_area_t left,right,viewport,root;
    lv_obj_get_coords(lv_obj_get_child(s_tiles,0),&left);
    lv_obj_get_coords(lv_obj_get_child(s_tiles,1),&right);
    lv_obj_get_content_coords(s_tiles,&viewport);
    lv_obj_get_content_coords(s_root,&root);
    if(left.y1!=right.y1 || left.x2>=right.x1 || viewport.y2-viewport.y1<16){
        lv_obj_add_flag(s_center_rule,LV_OBJ_FLAG_HIDDEN);return;
    }
    int32_t x=(left.x2+right.x1)/2-root.x1;
    int32_t y=viewport.y1+8-root.y1;
    int32_t height=viewport.y2-viewport.y1+1-16;
    if(lv_obj_get_x(s_center_rule)!=x || lv_obj_get_y(s_center_rule)!=y)
        lv_obj_set_pos(s_center_rule,x,y);
    if(lv_obj_get_width(s_center_rule)!=1 || lv_obj_get_height(s_center_rule)!=height)
        lv_obj_set_size(s_center_rule,1,height);
    lv_obj_remove_flag(s_center_rule,LV_OBJ_FLAG_HIDDEN);
}
static void tools_rule_deleted(lv_event_t *event)
{
    if(lv_event_get_target_obj(event)==s_center_rule)s_center_rule=NULL;
}
static void tools_rule_create(void)
{
    if(!ui_theme_is_studio())return;
    s_center_rule=ui_create_divider(s_root,0,0,1,1);
    if(!s_center_rule)return;
    lv_obj_add_flag(s_center_rule,LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_center_rule,tools_rule_deleted,LV_EVENT_DELETE,NULL);
    lv_obj_add_event_cb(s_tiles,tools_rule_update,LV_EVENT_LAYOUT_CHANGED,NULL);
    lv_obj_add_event_cb(s_tiles,tools_rule_update,LV_EVENT_SIZE_CHANGED,NULL);
    lv_obj_update_layout(s_root);
    tools_rule_update(NULL);
}

static void tools_size_changed(lv_event_t *event)
{
    (void)event;
    if (!s_tiles) return;
    if (ui_theme_is_studio()) {
        lv_obj_set_size(s_tiles, LV_PCT(100), lv_obj_get_content_height(s_root)-56);
        return;
    }
    int32_t width=lv_obj_get_content_width(s_root)-40;
    if(width>UI_PAGE_RAIL_WIDTH)width=UI_PAGE_RAIL_WIDTH;
    if(s_banner){
        lv_obj_set_width(s_banner,width);
        for(unsigned i=0;i<lv_obj_get_child_count(s_banner);i++)
            lv_obj_set_width(lv_obj_get_child(s_banner,i),width-40);
    }
    lv_obj_set_size(s_tiles,width,lv_obj_get_content_height(s_root)-142);
    lighting_layout();
}

void ui_tools_show(void)
{
    if (s_root && (!s_tiles || !s_body_labels[0] || !s_body_labels[1] ||
        !s_body_labels[2] || !s_body_labels[3] || (!ui_theme_is_studio() && !s_banner))) {
        lv_obj_delete(s_root);
    }
    if (s_root) {
        if (!s_lighting_button) lighting_button_create(s_root);
        if(!s_connection_timer)s_connection_timer=lv_timer_create(tools_connection_refresh,250,NULL);
        lv_obj_clear_flag(s_root, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(s_root);
        tools_connection_refresh(NULL);
        return;
    }

    s_root = lv_obj_create(lv_screen_active());
    lv_obj_add_event_cb(s_root,tools_deleted,LV_EVENT_DELETE,NULL);
    lv_obj_set_size(s_root, UI_PAGE_ROOT_WIDTH, UI_PAGE_ROOT_HEIGHT);
    lv_obj_set_pos(s_root, UI_PAGE_ROOT_X, UI_PAGE_ROOT_Y);
    lv_obj_clear_flag(s_root, LV_OBJ_FLAG_SCROLLABLE);
    ui_apply_root_style(s_root);
    bool studio = ui_theme_is_studio();
    if (studio) {
        /* Keep the standard tablet margins when the display is narrower. */
        int width = lv_display_get_horizontal_resolution(lv_obj_get_display(s_root)) - 48;
        if (width > 0 && width < 976) lv_obj_set_width(s_root, width);
        int height = lv_display_get_vertical_resolution(lv_obj_get_display(s_root)) - 176;
        if (height > 56 && height < 424) lv_obj_set_height(s_root, height);
        studio_text(s_root, "Tools", 0, 0, LV_PCT(100), UI_FONT_TITLE, UI_TEXT);
        s_tiles = studio_plane(s_root, 0, 56, LV_PCT(100), 368);
    } else {
        s_banner = ui_create_operator_page_header(s_root,"Tools",
            "Calibration and operator utilities",UI_PAGE_RAIL_WIDTH);
        watch_field(&s_banner);
        s_tiles = lv_obj_create(s_root);
        ui_apply_surface_role(s_tiles, UI_SURFACE_TRANSPARENT);
        lv_obj_set_pos(s_tiles, 20, 122);
    }
    watch_field(&s_tiles);
    ui_apply_scroll_surface(s_tiles);
    lv_obj_set_style_pad_all(s_tiles, 0, 0);
    lv_obj_add_flag(s_tiles, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_tiles, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_tiles, LV_SCROLLBAR_MODE_OFF);
    ui_responsive_cards(s_tiles, 340);
    if (studio) {
        lv_obj_set_style_pad_column(s_tiles, 16, 0);
        lv_obj_set_style_pad_row(s_tiles, 16, 0);
    }
    lv_obj_add_event_cb(s_root, tools_size_changed, LV_EVENT_SIZE_CHANGED, NULL);
    lv_obj_update_layout(s_root);
    tools_size_changed(NULL);

    add_tile(LV_SYMBOL_REFRESH, UI_OK_BRIGHT,
             "Calibration", "Tune and validate your printer.", 0);
    add_tile(LV_SYMBOL_IMAGE, UI_ACCENT_BRIGHT,
             "Bed mesh", "Probe and visualize the bed surface.", 1);
    add_tile(LV_SYMBOL_CHARGE, UI_WARN,
             "Devices", "Inspect devices and live readings.", 2);
    add_tile(LV_SYMBOL_PLAY, UI_OK_BRIGHT,
             "Macros", "Run available printer macros.", 3);
    tools_rule_create();
    lv_obj_send_event(s_tiles, LV_EVENT_SIZE_CHANGED, NULL);
    lighting_button_create(s_root);
    s_connection_timer=lv_timer_create(tools_connection_refresh,250,NULL);tools_connection_refresh(NULL);
}

void ui_tools_hide(void)
{
    /* Reopen under the current theme/density, as Files and Macros do. */
    if (s_root) lv_obj_delete(s_root);
    ui_shell_raise_topbar();
    ui_shell_raise_nav();
}
