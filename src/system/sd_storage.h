#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
class SDMMC_Class;
void sd_storage_init(SDMMC_Class& slot);
extern "C" {
#endif

typedef enum {
    SD_STORAGE_UNAVAILABLE,
    SD_STORAGE_READY,
    SD_STORAGE_EJECTED,
    SD_STORAGE_USB
} sd_storage_state_t;

// The launcher and LVGL call these on the main loop. USB callbacks only use raw I/O.
sd_storage_state_t sd_storage_state(void);
bool sd_storage_mount(void);
bool sd_storage_usage(uint64_t* total, uint64_t* free);
// Retry absent/failed cards on the main loop; explicit eject and USB stay latched.
void sd_storage_poll(void);
void sd_storage_probe(void);
bool sd_storage_eject(void);
bool sd_storage_take_usb(void);
void sd_storage_return_usb(bool remount);

// LVGL handles can outlive one frame. Keep their volume mounted until close.
bool sd_storage_hold_file(void);
void sd_storage_release_file(void);

#ifdef __cplusplus
}

int sd_storage_create_file(const char* path);
bool sd_storage_write_all(int fd, const void* data, size_t size);
bool sd_storage_sync_close(int fd);
#endif
