#include "meowkit_sim.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "system/settings_bridge.h"
#include "system/power_mgmt.h"
#include "system/sd_storage.h"
#include "ui_wifi_bridge.h"

static uint32_t elapsed;
static bool initialized;
static lv_disp_draw_buf_t draw_buffer;
static lv_color_t pixels[SIM_WIDTH * 48];
static uint8_t framebuffer[SIM_WIDTH * SIM_HEIGHT * 4];
static int touch_x, touch_y;
static bool touching, dirty;
static sd_storage_state_t previous_sd;

uint32_t millis(void) { return elapsed; }

static void flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *colors) {
    for (int y = area->y1; y <= area->y2; y++) {
        for (int x = area->x1; x <= area->x2; x++) {
            const uint16_t c = (colors++)->full;
            if (x < 0 || x >= SIM_WIDTH || y < 0 || y >= SIM_HEIGHT) continue;
            uint8_t *p = &framebuffer[(y * SIM_WIDTH + x) * 4];
            p[0] = ((c >> 11) & 31) * 255 / 31;
            p[1] = ((c >> 5) & 63) * 255 / 63;
            p[2] = (c & 31) * 255 / 31;
            p[3] = 255;
        }
    }
    dirty = true;
    lv_disp_flush_ready(driver);
}

static void read_pointer(lv_indev_drv_t *driver, lv_indev_data_t *data) {
    (void)driver;
    data->point.x = touch_x;
    data->point.y = touch_y;
    data->state = touching ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

static void show(lv_obj_t **target, void (*init)(void), lv_scr_load_anim_t animation) {
    _ui_screen_change(target, animation, 260, 0, init);
}

static void update_status(void) {
    int pct = power_battery_pct();
    if (ui_soc) {
        lv_label_set_text_fmt(ui_soc, "%d/100", pct);
        lv_obj_set_style_text_color(ui_soc, lv_color_white(), 0);
    }
    lv_obj_t *units[] = {ui_unit1, ui_unit2, ui_unit3, ui_unit4, ui_unit5};
    for (int i = 0; i < 5; i++) if (units[i]) {
        if (pct > i * 20) lv_obj_clear_flag(units[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(units[i], LV_OBJ_FLAG_HIDDEN);
    }
    sd_storage_state_t state = sd_storage_state();
    bool ready = state == SD_STORAGE_READY || state == SD_STORAGE_USB;
    if (ready) {
        lv_obj_clear_flag(ui_sd_on, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ui_sd_null, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ui_sd_on, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(ui_sd_null, LV_OBJ_FLAG_HIDDEN);
    }
    if (state != previous_sd && ui_sd_card_files && lv_scr_act() == ui_sd_card_files)
        ui_sd_card_files_refresh();
    previous_sd = state;
}

void sim_init(void) {
    if (initialized) return;
    initialized = true;
    elapsed = 1;
    lv_init();
    lv_disp_draw_buf_init(&draw_buffer, pixels, NULL, SIM_WIDTH * 48);
    static lv_disp_drv_t display;
    lv_disp_drv_init(&display);
    display.hor_res = SIM_WIDTH;
    display.ver_res = SIM_HEIGHT;
    display.draw_buf = &draw_buffer;
    display.flush_cb = flush;
    lv_disp_drv_register(&display);
    static lv_indev_drv_t pointer;
    lv_indev_drv_init(&pointer);
    pointer.type = LV_INDEV_TYPE_POINTER;
    pointer.read_cb = read_pointer;
    pointer.gesture_limit = 22;
    pointer.gesture_min_velocity = 3;
    lv_indev_drv_register(&pointer);
    settings_init();
    settings_load_all();
    ui_init();
    static const char *names[] = {"Dino", "Matrix Rain", "Audio Meter", "Retro TV", "PC Monitor", "Air Mouse", "BLE Spam", "BadUSB", "Infrared", "NFC", "Lyrebird"};
    const void *icons[] = {&ui_img_dino_png, &ui_img_matrix_rain_png, &ui_img_vu_meter_png,
        &ui_img_retro_tv_png, &ui_img_pc_montior_png, &ui_img_air_mouse_png, &ui_img_ble_spam_png,
        &ui_img_badusb_png, &ui_img_infrared_png, &ui_img_nfc_png, &ui_img_lyrebird_png};
    AppMenuEntry_t apps[11] = {0};
    for (int i = 0; i < 11; i++) {
        snprintf(apps[i].id, sizeof(apps[i].id), "app_%02d", i + 1);
        snprintf(apps[i].name, sizeof(apps[i].name), "%s", names[i]);
        apps[i].icon = icons[i];
    }
    ui_apps_menu_load_apps(apps, 11);
    previous_sd = sd_storage_state();
    update_status();
    lv_refr_now(NULL);
    sim_host_present(framebuffer);
    dirty = false;
}

void sim_pointer(int x, int y, int pressed) {
    touch_x = x < 0 ? 0 : x > 319 ? 319 : x;
    touch_y = y < 0 ? 0 : y > 239 ? 239 : y;
    touching = pressed != 0;
}

void sim_step(int milliseconds) {
    if (!initialized) return;
    if (milliseconds < 1) milliseconds = 1;
    if (milliseconds > 100) milliseconds = 100;
    elapsed += (uint32_t)milliseconds;
    settings_tick();
    update_status();
    lv_timer_handler();
    const char *selected = ui_apps_menu_get_selected_id();
    if (selected) {
        ui_apps_menu_clear_selected();
        sim_host_notice("本次仿真开放系统界面与应用目录；应用内部界面暂未开放。");
    }
    if (dirty) { sim_host_present(framebuffer); dirty = false; }
}

/* Port of Launcher::handlePhysicalNav(), excluding native application execution. */
void sim_nav(int key) {
    if (!initialized || lv_disp_get_default()->scr_to_load) return;
    lv_obj_t *cur = lv_scr_act();
    bool up = key == 0, right = key == 1, down = key == 2, left = key == 3;
    bool a = key == 4, b = key == 5;
    if (cur == ui_home) {
        if (left) show(&ui_apps_menu, ui_apps_menu_screen_init, LV_SCR_LOAD_ANIM_MOVE_RIGHT);
        else if (right) show(&ui_settings, ui_settings_screen_init, LV_SCR_LOAD_ANIM_MOVE_LEFT);
        else if (up) show(&ui_clock, ui_clock_screen_init, LV_SCR_LOAD_ANIM_MOVE_BOTTOM);
        else if (down) show(&ui_sd_card_files, ui_sd_card_files_screen_init, LV_SCR_LOAD_ANIM_MOVE_TOP);
        return;
    }
    if (cur == ui_apps_menu && right) { show(&ui_home, ui_home_screen_init, LV_SCR_LOAD_ANIM_MOVE_LEFT); return; }
    if (cur == ui_settings && left) { show(&ui_home, ui_home_screen_init, LV_SCR_LOAD_ANIM_MOVE_RIGHT); return; }
    if (cur == ui_sd_card_files) {
        if (up) { show(&ui_home, ui_home_screen_init, LV_SCR_LOAD_ANIM_MOVE_BOTTOM); return; }
        if (b) { ui_sd_card_files_action_back(); return; }
    }
    if (cur == ui_clock && down) { show(&ui_home, ui_home_screen_init, LV_SCR_LOAD_ANIM_MOVE_TOP); return; }
    if (cur == ui_manual) {
        if (a) ui_manual_enter_focused();
        if (b) show(&ui_clock, ui_clock_screen_init, LV_SCR_LOAD_ANIM_FADE_ON);
        if (left) ui_manual_set_focus(0);
        if (right) ui_manual_set_focus(1);
        return;
    }
    if (cur == ui_date_picker) {
        if (a) ui_date_picker_action_save();
        if (b) ui_date_picker_action_cancel();
        return;
    }
    if (cur == ui_time_picker) {
        if (a) ui_time_picker_action_save();
        if (b) ui_time_picker_action_cancel();
        return;
    }
    if (cur == ui_usb_msc) { if (a || b) ui_usb_msc_action(b); return; }
    if (cur == ui_wifi) {
        if (a) { ui_wifi_connect_focused(); return; }
        if (b) { show(&ui_settings, ui_settings_screen_init, LV_SCR_LOAD_ANIM_FADE_ON); return; }
    }
    if (cur == ui_tabview) {
        if (a) show(&ui_home, ui_home_screen_init, LV_SCR_LOAD_ANIM_FADE_ON);
        if (b) show(&ui_settings, ui_settings_screen_init, LV_SCR_LOAD_ANIM_FADE_ON);
        uint16_t tab = lv_tabview_get_tab_act(ui_tabview_settings);
        if (up && tab > 0) lv_tabview_set_act(ui_tabview_settings, tab - 1, LV_ANIM_ON);
        if (down && tab < 4) lv_tabview_set_act(ui_tabview_settings, tab + 1, LV_ANIM_ON);
        return;
    }
    if (cur == ui_t9_keyboard && b) {
        if (ui_t9_keyboard_is_connecting()) ui_t9_keyboard_cancel_connect();
        else { ui_t9_keyboard_cleanup(); show(&ui_wifi, ui_wifi_screen_init, LV_SCR_LOAD_ANIM_FADE_ON); }
        return;
    }
    if (a && cur != ui_apps_menu && cur != ui_settings && cur != ui_sd_card_files && cur != ui_clock)
        show(&ui_home, ui_home_screen_init, LV_SCR_LOAD_ANIM_FADE_ON);
}

void sim_route(int route) {
    if (!initialized || lv_disp_get_default()->scr_to_load) return;
    touching = false;
    switch (route) {
        case 0: show(&ui_home, ui_home_screen_init, LV_SCR_LOAD_ANIM_FADE_ON); break;
        case 1: show(&ui_apps_menu, ui_apps_menu_screen_init, LV_SCR_LOAD_ANIM_FADE_ON); break;
        case 2: show(&ui_clock, ui_clock_screen_init, LV_SCR_LOAD_ANIM_FADE_ON); break;
        case 3: show(&ui_settings, ui_settings_screen_init, LV_SCR_LOAD_ANIM_FADE_ON); break;
        case 4: show(&ui_sd_card_files, ui_sd_card_files_screen_init, LV_SCR_LOAD_ANIM_FADE_ON); break;
        case 5: show(&ui_tabview, ui_tabview_screen_init, LV_SCR_LOAD_ANIM_FADE_ON); break;
    }
}

const char *sim_state_json(void) {
    static char buffer[512];
    lv_obj_t *cur = lv_scr_act();
    const char *screen = cur == ui_home ? "home" : cur == ui_apps_menu ? "apps" :
        cur == ui_clock ? "clock" : cur == ui_settings ? "settings" : cur == ui_sd_card_files ? "sd" :
        cur == ui_tabview ? "details" : cur == ui_wifi ? "wifi" : cur == ui_t9_keyboard ? "keyboard" :
        cur == ui_manual ? "manual" : cur == ui_date_picker ? "date" : cur == ui_time_picker ? "time" :
        cur == ui_usb_msc ? "usb" : "other";
    snprintf(buffer, sizeof(buffer),
        "{\"screen\":\"%s\",\"brightness\":%d,\"volume\":%d,\"battery\":%d,\"charging\":%s,\"sd\":%d,\"wifi\":%s,\"connected\":%s,\"ble\":%s,\"tab\":%d}",
        screen, sys_get_brightness(), sys_get_volume(), power_battery_pct(),
        power_is_charging() ? "true" : "false", (int)sd_storage_state(),
        settings_get_wifi_en() ? "true" : "false", ui_wifi_bridge_is_connected() ? "true" : "false",
        settings_get_ble_en() ? "true" : "false", cur == ui_tabview ? (int)lv_tabview_get_tab_act(ui_tabview_settings) : -1);
    return buffer;
}
