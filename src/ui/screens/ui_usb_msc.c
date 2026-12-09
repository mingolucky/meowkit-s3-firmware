#include "../ui.h"
#include "../../system/sd_storage.h"
#include "../../system/usb_manager.h"
#include "../../system/usb_msc.h"

lv_obj_t * ui_usb_msc;
lv_obj_t * ui_usb_msc_bg;
lv_obj_t * ui_mascot_usb_msc;
lv_obj_t * ui_usb_msc_label;
lv_obj_t * ui_usb_msc_key_prompts_bg;
lv_obj_t * ui_usb_msc_key_a_bg;
lv_obj_t * ui_usb_msc_key_b_bg;
lv_obj_t * ui_usb_msc_key_a_eject;
lv_obj_t * ui_usb_msc_key_b_back;

static lv_timer_t * s_status_timer = NULL;
static lv_obj_t * s_stop_dialog = NULL;
static bool s_dialog_back = false;
static bool s_leave_after_stop = false;

static void close_stop_dialog(void)
{
    if (!s_stop_dialog) return;
    lv_msgbox_close(s_stop_dialog);
    s_stop_dialog = NULL;
}

static void stop_confirm_cb(lv_event_t * e)
{
    bool stop = lv_msgbox_get_active_btn(lv_event_get_current_target(e)) == 1;
    close_stop_dialog();
    if (stop) {
        s_leave_after_stop = s_dialog_back;
        usb_manager_release(USB_MODE_MSC);
    }
}

void ui_usb_msc_action(bool back)
{
    if (s_stop_dialog) {
        if (back) close_stop_dialog();
        return;
    }
    if (usb_msc_get_state() == USB_MSC_SHARING) {
        static const char * buttons[] = {"Cancel", "Stop", ""};
        s_dialog_back = back;
        s_stop_dialog = lv_msgbox_create(NULL, "Stop USB sharing?",
            "Safely eject the drive on your computer before stopping.", buttons, false);
        lv_obj_set_width(s_stop_dialog, 285);
        lv_obj_center(s_stop_dialog);
        lv_obj_add_event_cb(s_stop_dialog, stop_confirm_cb, LV_EVENT_VALUE_CHANGED, NULL);
        return;
    }
    if (back && !usb_msc_is_active()) {
        _ui_screen_change(&ui_settings, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0, &ui_settings_screen_init);
    } else if (back) {
        s_leave_after_stop = true;
    }
}

static void key_click_cb(lv_event_t * e)
{
    ui_usb_msc_action(lv_event_get_user_data(e) != NULL);
}

static void _msc_status_cb(lv_timer_t * t)
{
    (void)t;
    if (!ui_usb_msc_label || lv_scr_act() != ui_usb_msc) return;
    const usb_msc_state_t state = usb_msc_get_state();
    if (state != USB_MSC_SHARING) close_stop_dialog();
    if (s_leave_after_stop && !usb_msc_is_active()) {
        s_leave_after_stop = false;
        _ui_screen_change(&ui_settings, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0, &ui_settings_screen_init);
        return;
    }

    switch (state) {
    case USB_MSC_SHARING:
        lv_label_set_text_fmt(ui_usb_msc_label,
            "USB sharing  %lu KiB\nSafely eject on your computer.",
            usb_msc_bytes_transferred() / 1024UL);
        break;
    case USB_MSC_STOPPING:
        lv_label_set_text(ui_usb_msc_label, "Finishing SD access...");
        break;
    case USB_MSC_HOST_EJECTED:
    case USB_MSC_STOPPED:
        lv_label_set_text(ui_usb_msc_label, sd_storage_state() == SD_STORAGE_READY
            ? "USB stopped. Card ready on MK."
            : "USB stopped. Mount SD in System.");
        break;
    case USB_MSC_ERROR:
        lv_label_set_text(ui_usb_msc_label, "Transfer interrupted. Check copied files.");
        break;
    case USB_MSC_OFF:
        break;
    }
}

void ui_usb_msc_screen_init(void)
{
    ui_usb_msc = lv_obj_create(NULL);
    lv_obj_clear_flag(ui_usb_msc, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_usb_msc, lv_color_black(), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_usb_msc, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_usb_msc_bg = lv_img_create(ui_usb_msc);
    lv_img_set_src(ui_usb_msc_bg, &ui_img_background_png);
    lv_obj_set_width(ui_usb_msc_bg, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_usb_msc_bg, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_usb_msc_bg, LV_ALIGN_CENTER);
    lv_obj_add_flag(ui_usb_msc_bg, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_usb_msc_bg, LV_OBJ_FLAG_SCROLLABLE);

    ui_mascot_usb_msc = lv_img_create(ui_usb_msc);
    lv_img_set_src(ui_mascot_usb_msc, &ui_img_mascot_usb_msc_png);
    lv_obj_set_width(ui_mascot_usb_msc, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_mascot_usb_msc, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_mascot_usb_msc, 0);
    lv_obj_set_y(ui_mascot_usb_msc, 25);
    lv_obj_add_flag(ui_mascot_usb_msc, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_mascot_usb_msc, LV_OBJ_FLAG_SCROLLABLE);

    ui_usb_msc_label = lv_label_create(ui_usb_msc);
    lv_obj_set_width(ui_usb_msc_label, 282);
    lv_obj_set_height(ui_usb_msc_label, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_usb_msc_label, 19);
    lv_obj_set_y(ui_usb_msc_label, 15);
    lv_label_set_text(ui_usb_msc_label, "connecting");
    lv_obj_set_style_text_color(ui_usb_msc_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_usb_msc_label, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_usb_msc_label, &ui_font_name_14, LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_usb_msc_key_prompts_bg = lv_img_create(ui_usb_msc);
    lv_img_set_src(ui_usb_msc_key_prompts_bg, &ui_img_key_prompts_bg_png);
    lv_obj_set_width(ui_usb_msc_key_prompts_bg, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_usb_msc_key_prompts_bg, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_usb_msc_key_prompts_bg, 168);
    lv_obj_set_y(ui_usb_msc_key_prompts_bg, 204);
    lv_obj_add_flag(ui_usb_msc_key_prompts_bg, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_usb_msc_key_prompts_bg, LV_OBJ_FLAG_SCROLLABLE);

    // Touch keys and physical A/B share the same storage actions.
    ui_usb_msc_key_a_bg = lv_img_create(ui_usb_msc);
    lv_img_set_src(ui_usb_msc_key_a_bg, &ui_img_key_a_png);
    lv_obj_set_width(ui_usb_msc_key_a_bg, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_usb_msc_key_a_bg, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_usb_msc_key_a_bg, 171);
    lv_obj_set_y(ui_usb_msc_key_a_bg, 207);
    lv_obj_add_flag(ui_usb_msc_key_a_bg, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_usb_msc_key_a_bg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui_usb_msc_key_a_bg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ui_usb_msc_key_a_bg, key_click_cb, LV_EVENT_CLICKED, NULL);

    ui_usb_msc_key_b_bg = lv_img_create(ui_usb_msc);
    lv_img_set_src(ui_usb_msc_key_b_bg, &ui_img_key_b_png);
    lv_obj_set_width(ui_usb_msc_key_b_bg, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_usb_msc_key_b_bg, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_usb_msc_key_b_bg, 241);
    lv_obj_set_y(ui_usb_msc_key_b_bg, 207);
    lv_obj_add_flag(ui_usb_msc_key_b_bg, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_usb_msc_key_b_bg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui_usb_msc_key_b_bg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ui_usb_msc_key_b_bg, key_click_cb, LV_EVENT_CLICKED, ui_usb_msc_key_b_bg);

    // Key labels
    ui_usb_msc_key_a_eject = lv_label_create(ui_usb_msc);
    lv_obj_set_width(ui_usb_msc_key_a_eject, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_usb_msc_key_a_eject, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_usb_msc_key_a_eject, 195);
    lv_obj_set_y(ui_usb_msc_key_a_eject, 210);
    lv_label_set_text(ui_usb_msc_key_a_eject, "Stop");
    lv_obj_set_style_text_color(ui_usb_msc_key_a_eject, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_usb_msc_key_a_eject, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_usb_msc_key_a_eject, &ui_font_name_14, LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_usb_msc_key_b_back = lv_label_create(ui_usb_msc);
    lv_obj_set_width(ui_usb_msc_key_b_back, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_usb_msc_key_b_back, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_usb_msc_key_b_back, 265);
    lv_obj_set_y(ui_usb_msc_key_b_back, 210);
    lv_label_set_text(ui_usb_msc_key_b_back, "Back");
    lv_obj_set_style_text_color(ui_usb_msc_key_b_back, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_usb_msc_key_b_back, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_usb_msc_key_b_back, &ui_font_name_14, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Refresh status while the USB screen is open.
    s_status_timer = lv_timer_create(_msc_status_cb, 1000, NULL);
}

void ui_usb_msc_screen_destroy(void)
{
    close_stop_dialog();
    s_leave_after_stop = false;
    if(s_status_timer) { lv_timer_del(s_status_timer); s_status_timer = NULL; }
    if(ui_usb_msc) lv_obj_del(ui_usb_msc);

    ui_usb_msc                = NULL;
    ui_usb_msc_bg             = NULL;
    ui_mascot_usb_msc         = NULL;
    ui_usb_msc_label          = NULL;
    ui_usb_msc_key_prompts_bg = NULL;
    ui_usb_msc_key_a_bg       = NULL;
    ui_usb_msc_key_b_bg       = NULL;
    ui_usb_msc_key_a_eject    = NULL;
    ui_usb_msc_key_b_back     = NULL;
}
