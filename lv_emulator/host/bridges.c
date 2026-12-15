#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "Arduino.h"
#include "esp_system.h"
#include "nvs.h"
#include "../../src/ui/ui_wifi_bridge.h"
#include "../../src/ui/ui_rtc_bridge.h"
#include "../../src/ui/ui_sd_bridge.h"
#include "../../src/system/settings_bridge.h"
#include "../../src/system/persist.h"
#include "../../src/system/sd_storage.h"
#include "../../src/system/usb_manager.h"
#include "../../src/system/usb_msc.h"
#include "../../src/system/power_mgmt.h"
#include "../../src/system/recovery.h"

/* Implemented by the browser host. Neither hook accesses a physical device. */
extern void sim_host_notice(const char *message);
extern void sim_host_reset(void);

static void copy_text(char *dest, int length, const char *text)
{
    if (!dest || length <= 0) return;
    if (!text) text = "";
    size_t count = strlen(text);
    if (count >= (size_t)length) count = (size_t)length - 1;
    memmove(dest, text, count);
    dest[count] = '\0';
}

typedef struct { char key[24]; char value[128]; } SimSetting;
static SimSetting s_settings[32];
static unsigned s_setting_count;

static const char *find_setting(const char *key)
{
    if (!key) return NULL;
    for (unsigned i = 0; i < s_setting_count; ++i)
        if (!strcmp(s_settings[i].key, key)) return s_settings[i].value;
    return NULL;
}

bool persist_init(void) { return true; }
bool persist_set_str(const char *key, const char *value)
{
    if (!key || !value || strlen(key) >= sizeof(s_settings[0].key) ||
        strlen(value) >= sizeof(s_settings[0].value)) return false;
    unsigned i;
    for (i = 0; i < s_setting_count; ++i)
        if (!strcmp(s_settings[i].key, key)) break;
    if (i == s_setting_count) {
        if (s_setting_count == sizeof(s_settings) / sizeof(s_settings[0])) return false;
        ++s_setting_count;
        copy_text(s_settings[i].key, sizeof(s_settings[i].key), key);
    }
    copy_text(s_settings[i].value, sizeof(s_settings[i].value), value);
    return true;
}
bool persist_get_str(const char *key, char *buf, size_t length, const char *fallback)
{
    const char *value = find_setting(key);
    if (!buf || !length) return false;
    copy_text(buf, (int)length, value ? value : fallback);
    return value != NULL;
}
int persist_get_int(const char *key, int fallback)
{
    const char *value = find_setting(key);
    return value ? (int)strtol(value, NULL, 10) : fallback;
}
bool persist_set_int(const char *key, int value)
{
    char text[24];
    snprintf(text, sizeof(text), "%d", value);
    return persist_set_str(key, text);
}
uint32_t persist_get_u32(const char *key, uint32_t fallback)
{
    const char *value = find_setting(key);
    return value ? (uint32_t)strtoul(value, NULL, 10) : fallback;
}
bool persist_set_u32(const char *key, uint32_t value)
{
    char text[24];
    snprintf(text, sizeof(text), "%lu", (unsigned long)value);
    return persist_set_str(key, text);
}
bool persist_erase_key(const char *key)
{
    if (!key) return false;
    for (unsigned i = 0; i < s_setting_count; ++i) {
        if (strcmp(s_settings[i].key, key)) continue;
        s_settings[i] = s_settings[--s_setting_count];
        return true;
    }
    return false;
}
bool persist_erase_all(void) { s_setting_count = 0; return true; }

static int clamp_percent(int value) { return value < 0 ? 0 : value > 100 ? 100 : value; }
void settings_init(void) {}
void settings_load_all(void) {}
void settings_tick(void) {}
void settings_flush(void) {}
void sys_apply_brightness(int value) { persist_set_int(PKEY_BRIGHTNESS, value < 20 ? 20 : clamp_percent(value)); }
void settings_set_brightness(int value) { sys_apply_brightness(value); }
int sys_get_brightness(void) { return persist_get_int(PKEY_BRIGHTNESS, 50); }
void settings_set_disp_timeout(int value) { persist_set_int(PKEY_DISP_TIMEOUT, value < 0 ? 0 : value); }
int settings_get_disp_timeout(void) { return persist_get_int(PKEY_DISP_TIMEOUT, 60); }
void sys_apply_volume(int value) { persist_set_int(PKEY_VOLUME, clamp_percent(value)); }
void settings_set_volume(int value) { sys_apply_volume(value); }
int sys_get_volume(void) { return persist_get_int(PKEY_VOLUME, 50); }
void sys_apply_key_sound(int value) { persist_set_int(PKEY_KEY_SOUND, value != 0); }
void settings_set_key_sound(int value) { sys_apply_key_sound(value); }
bool sys_get_key_sound(void) { return persist_get_int(PKEY_KEY_SOUND, 1) != 0; }
void sys_apply_led(int value) { persist_set_int(PKEY_LED_BRIGHT, clamp_percent(value)); }
void settings_set_led_bright(int value) { sys_apply_led(value); }
int sys_get_led(void) { return persist_get_int(PKEY_LED_BRIGHT, 30); }
void settings_set_led_color(uint32_t value) { persist_set_u32(PKEY_LED_COLOR, value & 0xffffffu); }
uint32_t settings_get_led_color(void) { return persist_get_u32(PKEY_LED_COLOR, 0xffffffu); }
void settings_set_led_effect(int value) { persist_set_int(PKEY_LED_EFFECT, value); }
int settings_get_led_effect(void) { return persist_get_int(PKEY_LED_EFFECT, 1); }
void settings_set_ble_name(const char *name)
{
    if (!name) return;
    char trimmed[21];
    copy_text(trimmed, sizeof(trimmed), name);
    persist_set_str(PKEY_BLE_NAME, trimmed);
}
void settings_get_ble_name(char *buf, int length) { persist_get_str(PKEY_BLE_NAME, buf, (size_t)(length > 0 ? length : 0), "MeowKit"); }
void settings_set_ble_en(int value) { persist_set_int(PKEY_BLE_EN, value != 0); }
bool settings_get_ble_en(void) { return persist_get_int(PKEY_BLE_EN, 0) != 0; }

typedef struct { const char *ssid; int rssi; bool encrypted; } SimAP;
static const SimAP s_aps[] = {
    {"MeowKit Lab", -38, true}, {"Maker Studio", -57, true}, {"Guest Network", -72, false}
};
static wifi_bridge_status_t s_wifi_status = WIFI_BRIDGE_IDLE;
static bool s_scanning, s_scan_complete;
static uint32_t s_scan_start, s_connect_start;
static char s_pending_ssid[33], s_current_ssid[33], s_saved_ssid[33], s_saved_password[65];
static bool s_connect_fail;

static void wifi_update(void)
{
    uint32_t now = millis();
    if (s_scanning && now - s_scan_start >= 600) {
        s_scanning = false;
        s_scan_complete = true;
    }
    if (s_wifi_status == WIFI_BRIDGE_CONNECTING && now - s_connect_start >= 900) {
        s_wifi_status = s_connect_fail ? WIFI_BRIDGE_FAILED : WIFI_BRIDGE_CONNECTED;
        if (!s_connect_fail) {
            copy_text(s_current_ssid, sizeof(s_current_ssid), s_pending_ssid);
            copy_text(s_saved_ssid, sizeof(s_saved_ssid), s_pending_ssid);
            persist_set_str(PKEY_WIFI_SSID, s_saved_ssid);
            persist_set_str(PKEY_WIFI_PASS, s_saved_password);
        }
    }
}
void ui_wifi_bridge_init(void) {}
void ui_wifi_bridge_scan(void)
{
    if (!settings_get_wifi_en()) return;
    s_scanning = true;
    s_scan_complete = false;
    s_scan_start = millis();
}
void ui_wifi_bridge_start_scan(void) { ui_wifi_bridge_scan(); }
void ui_wifi_bridge_stop_scan(void) { s_scanning = false; s_scan_complete = false; }
bool ui_wifi_bridge_is_scanning(void) { wifi_update(); return s_scanning; }
bool ui_wifi_bridge_scan_complete(void) { wifi_update(); return s_scan_complete; }
int ui_wifi_bridge_get_scan_count(void) { wifi_update(); return s_scan_complete ? 3 : 0; }
void ui_wifi_bridge_get_ssid(int i, char *buf, int length) { copy_text(buf, length, i >= 0 && i < 3 ? s_aps[i].ssid : ""); }
int ui_wifi_bridge_get_rssi(int i) { return i >= 0 && i < 3 ? s_aps[i].rssi : -100; }
bool ui_wifi_bridge_is_encrypted(int i) { return i >= 0 && i < 3 && s_aps[i].encrypted; }
bool ui_wifi_bridge_get_ap(int i, char *ssid, int length, int *pct, bool *saved)
{
    if (i < 0 || i >= ui_wifi_bridge_get_scan_count()) return false;
    copy_text(ssid, length, s_aps[i].ssid);
    if (pct) *pct = clamp_percent(2 * (s_aps[i].rssi + 100));
    if (saved) *saved = !strcmp(s_saved_ssid, s_aps[i].ssid);
    return true;
}
void ui_wifi_bridge_set_pending_ssid(const char *ssid) { copy_text(s_pending_ssid, sizeof(s_pending_ssid), ssid); }
void ui_wifi_bridge_connect(const char *ssid, const char *password)
{
    if (!settings_get_wifi_en()) return;
    ui_wifi_bridge_set_pending_ssid(ssid);
    copy_text(s_saved_password, sizeof(s_saved_password), password);
    s_connect_fail = !ssid || !ssid[0] || (password && !strcmp(password, "wrong"));
    s_wifi_status = WIFI_BRIDGE_CONNECTING;
    s_connect_start = millis();
}
void ui_wifi_bridge_connect_saved(const char *ssid) { ui_wifi_bridge_connect(ssid, s_saved_password); }
void ui_wifi_bridge_connect_pending(const char *password) { ui_wifi_bridge_connect(s_pending_ssid, password); }
void ui_wifi_bridge_disconnect(void) { s_wifi_status = WIFI_BRIDGE_IDLE; s_current_ssid[0] = '\0'; }
wifi_bridge_status_t ui_wifi_bridge_get_status(void) { wifi_update(); return s_wifi_status; }
bool ui_wifi_bridge_is_connected(void) { return ui_wifi_bridge_get_status() == WIFI_BRIDGE_CONNECTED; }
const char *ui_wifi_bridge_get_current_ssid(void) { wifi_update(); return s_current_ssid; }
void ui_wifi_bridge_get_ip(char *buf, int length) { copy_text(buf, length, ui_wifi_bridge_is_connected() ? "192.0.2.42" : ""); }
void ui_wifi_bridge_get_status_text(char *buf, int length)
{
    wifi_bridge_status_t status = ui_wifi_bridge_get_status();
    copy_text(buf, length, !settings_get_wifi_en() ? "Wi-Fi off" :
        status == WIFI_BRIDGE_CONNECTED ? "Connected (simulated)" :
        status == WIFI_BRIDGE_CONNECTING ? "Connecting..." :
        status == WIFI_BRIDGE_FAILED ? "Connection failed" : "Not connected");
}
void ui_wifi_bridge_forget(const char *ssid)
{
    if (ssid && !strcmp(ssid, s_saved_ssid)) {
        s_saved_ssid[0] = s_saved_password[0] = '\0';
        persist_erase_key(PKEY_WIFI_SSID);
        persist_erase_key(PKEY_WIFI_PASS);
        if (!strcmp(ssid, s_current_ssid)) ui_wifi_bridge_disconnect();
    }
}
void ui_wifi_bridge_get_saved_pass(char *buf, int length) { copy_text(buf, length, s_saved_password); }
void settings_set_wifi_en(int value)
{
    persist_set_int(PKEY_WIFI_EN, value != 0);
    if (!value) { ui_wifi_bridge_disconnect(); ui_wifi_bridge_stop_scan(); }
}
bool settings_get_wifi_en(void) { return persist_get_int(PKEY_WIFI_EN, 1) != 0; }

static time_t s_rtc_offset;
static int s_weekday_override = -1;
static bool rtc_get_tm(struct tm *out)
{
    time_t value = time(NULL) + s_rtc_offset;
    struct tm *current = localtime(&value);
    if (!current) return false;
    *out = *current;
    return true;
}
void ui_rtc_bridge_register(void *unused) { (void)unused; }
bool ui_rtc_bridge_get(uint16_t *year, uint8_t *month, uint8_t *day, uint8_t *weekday,
                       uint8_t *hour, uint8_t *minute, uint8_t *second)
{
    struct tm current;
    if (!rtc_get_tm(&current)) return false;
    if (year) *year = (uint16_t)(current.tm_year + 1900);
    if (month) *month = (uint8_t)(current.tm_mon + 1);
    if (day) *day = (uint8_t)current.tm_mday;
    if (weekday) *weekday = (uint8_t)(s_weekday_override < 0 ? current.tm_wday : s_weekday_override);
    if (hour) *hour = (uint8_t)current.tm_hour;
    if (minute) *minute = (uint8_t)current.tm_min;
    if (second) *second = (uint8_t)current.tm_sec;
    return true;
}
bool ui_rtc_bridge_set_date(uint16_t year, uint8_t month, uint8_t day)
{
    struct tm current;
    if (!rtc_get_tm(&current) || month < 1 || month > 12 || day < 1 || day > 31) return false;
    current.tm_year = (int)year - 1900; current.tm_mon = month - 1; current.tm_mday = day;
    current.tm_isdst = -1;
    time_t desired = mktime(&current);
    if (desired == (time_t)-1) return false;
    s_rtc_offset = desired - time(NULL);
    s_weekday_override = -1;
    return true;
}
bool ui_rtc_bridge_set_time(uint8_t hour, uint8_t minute, uint8_t second)
{
    struct tm current;
    if (!rtc_get_tm(&current) || hour > 23 || minute > 59 || second > 59) return false;
    current.tm_hour = hour; current.tm_min = minute; current.tm_sec = second; current.tm_isdst = -1;
    time_t desired = mktime(&current);
    if (desired == (time_t)-1) return false;
    s_rtc_offset = desired - time(NULL);
    return true;
}
bool ui_rtc_bridge_set_weekday(uint8_t weekday) { if (weekday > 6) return false; s_weekday_override = weekday; return true; }

static sd_storage_state_t s_sd_state = SD_STORAGE_READY;
static bool s_card_present = true;
static unsigned s_open_files;
static usb_mode_t s_usb_mode = USB_MODE_NONE;
static usb_msc_state_t s_usb_state = USB_MSC_OFF;

sd_storage_state_t sd_storage_state(void) { return s_sd_state; }
bool sd_storage_mount(void) { if (!s_card_present || s_sd_state == SD_STORAGE_USB) return false; s_sd_state = SD_STORAGE_READY; return true; }
void sd_storage_poll(void) { if (s_sd_state == SD_STORAGE_UNAVAILABLE && s_card_present) sd_storage_mount(); }
void sd_storage_probe(void) { if (!s_card_present && !s_open_files && s_sd_state == SD_STORAGE_READY) s_sd_state = SD_STORAGE_UNAVAILABLE; }
bool sd_storage_eject(void) { if (s_open_files || s_sd_state != SD_STORAGE_READY) return false; s_sd_state = SD_STORAGE_EJECTED; return true; }
bool sd_storage_usage(uint64_t *total, uint64_t *free_bytes)
{
    if (!total || !free_bytes || s_sd_state != SD_STORAGE_READY) return false;
    *total = 32ULL * 1024 * 1024 * 1024; *free_bytes = 24ULL * 1024 * 1024 * 1024;
    return true;
}
bool sd_storage_take_usb(void)
{
    if (!s_card_present || s_open_files || s_sd_state == SD_STORAGE_USB || s_sd_state == SD_STORAGE_EJECTED) return false;
    s_sd_state = SD_STORAGE_USB;
    return true;
}
void sd_storage_return_usb(bool remount) { if (s_sd_state == SD_STORAGE_USB) { s_sd_state = SD_STORAGE_UNAVAILABLE; if (remount) sd_storage_mount(); } }
bool sd_storage_hold_file(void) { if (s_sd_state != SD_STORAGE_READY) return false; ++s_open_files; return true; }
void sd_storage_release_file(void) { if (s_open_files) --s_open_files; }

typedef struct { const char *parent; const char *name; int directory; } SimEntry;
static const SimEntry s_entries[] = {
    {"/", "apps", 1}, {"/", "infrared", 1}, {"/", "nfc", 1}, {"/", "README.txt", 0},
    {"/apps", "badusb", 1}, {"/apps/badusb", "hello.txt", 0},
    {"/infrared", "Saved Remotes", 1}, {"/infrared/Saved Remotes", "TV.ir", 0},
    {"/nfc", "Demo Card.nfc", 0}
};
int ui_sd_list_dir(const char *path, ui_sd_visit_cb visit, void *user)
{
    if (!path || !visit || s_sd_state != SD_STORAGE_READY) return -1;
    bool directory_exists = !strcmp(path, "/");
    for (unsigned i = 0; i < sizeof(s_entries) / sizeof(s_entries[0]); ++i) {
        if (!strcmp(s_entries[i].parent, path)) {
            directory_exists = true;
            visit(s_entries[i].name, s_entries[i].directory, user);
        }
    }
    return directory_exists ? 0 : -1;
}

void usb_manager_init(void) {}
void usb_manager_poll(void) {}
usb_mode_t usb_manager_get_active(void) { return s_usb_mode; }
int usb_manager_request(usb_mode_t mode)
{
    if (mode == USB_MODE_NONE) { usb_msc_disable(); return 1; }
    if (mode == USB_MODE_MSC) {
        if (s_usb_mode == USB_MODE_MSC) return 1;
        if (!sd_storage_take_usb()) return 0;
        s_usb_mode = mode; s_usb_state = USB_MSC_SHARING;
        sim_host_notice("USB storage is simulated. No browser USB or device access is performed.");
        return 1;
    }
    sim_host_notice("Hardware USB HID is unavailable in the browser UI simulator.");
    return 0;
}
void usb_manager_release(usb_mode_t mode) { if (s_usb_mode == mode) usb_manager_request(USB_MODE_NONE); }
int usb_msc_enable(void) { return usb_manager_request(USB_MODE_MSC); }
void usb_msc_disable(void)
{
    if (s_usb_mode == USB_MODE_MSC) {
        s_usb_mode = USB_MODE_NONE; s_usb_state = USB_MSC_STOPPED;
        sd_storage_return_usb(true);
    }
}
int usb_msc_is_active(void) { return s_usb_mode == USB_MODE_MSC; }
usb_msc_state_t usb_msc_get_state(void) { return s_usb_state; }
unsigned long usb_msc_bytes_transferred(void) { return 0; }

static int s_battery_percent = 83;
static bool s_charging;
static uint32_t s_activity_time;
int power_battery_pct(void) { return s_battery_percent; }
bool power_is_charging(void) { return s_charging; }
bool power_is_low_battery(void) { return !s_charging && s_battery_percent <= POWER_WARN_BAT_PCT; }
bool power_is_critical_battery(void) { return !s_charging && s_battery_percent <= POWER_CRIT_BAT_PCT; }
bool power_vbus_present(void) { return s_charging; }
bool power_is_ready(void) { return true; }
void power_tick(void) {}
void power_reset_sleep_timer(void) { s_activity_time = millis(); }
uint32_t power_idle_seconds(void) { return (millis() - s_activity_time) / 1000u; }
void power_shutdown(void) { sim_host_notice("Power-off is simulated; the browser stays open."); }
void power_enter_ship_mode(void) { sim_host_notice("Shipping mode requires physical MeowKit-S3 hardware."); }
void power_deep_sleep(uint32_t seconds) { (void)seconds; sim_host_notice("Deep sleep is unavailable in the browser simulator."); }
void power_set_pre_shutdown_cb(void (*callback)(void)) { (void)callback; }
void power_set_warn_cb(void (*callback)(int)) { (void)callback; }

void esp_restart(void) { sim_host_reset(); }
uint32_t esp_get_free_heap_size(void) { return 4u * 1024u * 1024u; }
uint32_t esp_get_minimum_free_heap_size(void) { return 3u * 1024u * 1024u; }
esp_err_t nvs_get_stats(const char *partition, nvs_stats_t *stats)
{
    (void)partition;
    if (!stats) return ESP_ERR_INVALID_ARG;
    stats->used_entries = 20u + s_setting_count;
    stats->total_entries = 126;
    stats->free_entries = stats->total_entries - stats->used_entries;
    stats->namespace_count = 1;
    return ESP_OK;
}
void recovery_factory_reset(void)
{
    persist_erase_all();
    s_wifi_status = WIFI_BRIDGE_IDLE;
    s_scanning = s_scan_complete = false;
    s_pending_ssid[0] = s_current_ssid[0] = s_saved_ssid[0] = s_saved_password[0] = '\0';
    s_rtc_offset = 0; s_weekday_override = -1;
    s_sd_state = s_card_present ? SD_STORAGE_READY : SD_STORAGE_UNAVAILABLE;
    s_usb_mode = USB_MODE_NONE; s_usb_state = USB_MSC_OFF;
    sim_host_notice("Simulator settings reset. Physical device settings were not touched.");
    sim_host_reset();
}

/* Optional browser-panel controls; all changes remain in this WASM instance. */
void sim_bridge_set_battery(int percent, bool charging) { s_battery_percent = clamp_percent(percent); s_charging = charging; }
void sim_bridge_set_sd_present(bool present)
{
    s_card_present = present;
    if (!present) {
        s_sd_state = SD_STORAGE_UNAVAILABLE;
        if (s_usb_mode == USB_MODE_MSC) { s_usb_mode = USB_MODE_NONE; s_usb_state = USB_MSC_ERROR; }
    } else if (s_sd_state == SD_STORAGE_UNAVAILABLE) s_sd_state = SD_STORAGE_READY;
}

void sim_set_battery(int percent, int charging) { sim_bridge_set_battery(percent, charging != 0); }
void sim_set_sd(int inserted) { sim_bridge_set_sd_present(inserted != 0); }
void sim_set_wifi(int enabled) { settings_set_wifi_en(enabled); }
