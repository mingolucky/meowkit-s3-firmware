/**
 * @file usb_msc.h
 * @brief USB Mass Storage Class — exposes SD card as U-disk to a host PC.
 *
 * Local FAT is unmounted before raw access, and restored once raw I/O stops.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    USB_MSC_OFF, USB_MSC_SHARING, USB_MSC_HOST_EJECTED,
    USB_MSC_ERROR, USB_MSC_STOPPING, USB_MSC_STOPPED
} usb_msc_state_t;

/** Start USB MSC — dismount SD FAT-FS and expose raw sectors to host.
 *  Returns 1 on success, 0 on failure (FAT-FS is remounted on failure). */
int  usb_msc_enable(void);

/** Stop USB MSC. If I/O is still in flight, poll/retry before switching modes. */
void usb_msc_disable(void);

/** Returns 1 while MSC session is active (between enable and disable). */
int  usb_msc_is_active(void);
usb_msc_state_t usb_msc_get_state(void);

/** Cumulative bytes transferred (read + write) since last enable(). */
unsigned long usb_msc_bytes_transferred(void);

#ifdef __cplusplus
}
#endif
