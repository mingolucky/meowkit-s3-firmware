#include "sd_storage.h"
#include "../bsp/sdmmc/SDMMC_Class.hpp"
#include <Arduino.h>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

static SDMMC_Class* s_slot = nullptr;
static sd_storage_state_t s_state = SD_STORAGE_UNAVAILABLE;
static unsigned s_open_files = 0;
static uint32_t s_last_mount_attempt = 0;
static constexpr uint32_t kMountRetryMs = 2000;

void sd_storage_init(SDMMC_Class& slot)
{
    s_slot = &slot;
    sd_storage_mount();
}

sd_storage_state_t sd_storage_state(void) { return s_state; }

bool sd_storage_mount(void)
{
    if (!s_slot || s_state == SD_STORAGE_USB) return false;
    if (s_state == SD_STORAGE_READY) return true;
    s_state = s_slot->begin() ? SD_STORAGE_READY : SD_STORAGE_UNAVAILABLE;
    s_last_mount_attempt = millis();
    return s_state == SD_STORAGE_READY;
}

void sd_storage_poll(void)
{
    if (!s_slot || s_state != SD_STORAGE_UNAVAILABLE || s_open_files) return;
    if ((uint32_t)(millis() - s_last_mount_attempt) < kMountRetryMs) return;
    sd_storage_mount();
}

bool sd_storage_usage(uint64_t* total, uint64_t* free)
{
    return total && free && s_state == SD_STORAGE_READY && s_slot->volumeUsage(*total, *free);
}

void sd_storage_probe(void)
{
    if (!s_slot || s_state != SD_STORAGE_READY || s_open_files || s_slot->isPresent()) return;
    s_slot->end();
    s_state = SD_STORAGE_UNAVAILABLE;
}

bool sd_storage_eject(void)
{
    if (s_state != SD_STORAGE_READY || s_open_files) return false;
    s_slot->end();
    s_state = SD_STORAGE_EJECTED;
    return true;
}

bool sd_storage_take_usb(void)
{
    if (!s_slot || s_open_files || s_state == SD_STORAGE_USB || s_state == SD_STORAGE_EJECTED)
        return false;
    s_slot->end();
    s_state = SD_STORAGE_USB;
    return true;
}

void sd_storage_return_usb(bool remount)
{
    if (s_state != SD_STORAGE_USB) return;
    s_state = SD_STORAGE_UNAVAILABLE;
    if (remount) sd_storage_mount();
}

bool sd_storage_hold_file(void)
{
    if (s_state != SD_STORAGE_READY) return false;
    ++s_open_files;
    return true;
}

void sd_storage_release_file(void) { --s_open_files; }

int sd_storage_create_file(const char* path)
{
    if (s_state != SD_STORAGE_READY) {
        errno = ENODEV;
        return -1;
    }
    if (!path || path[0] != '/') {
        errno = EINVAL;
        return -1;
    }
    char absolute[256];
    int length = snprintf(absolute, sizeof(absolute), "/sdcard%s", path);
    if (length < 0 || (size_t)length >= sizeof(absolute)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    return open(absolute, O_WRONLY | O_CREAT | O_EXCL, 0666);
}

bool sd_storage_write_all(int fd, const void* data, size_t size)
{
    auto bytes = static_cast<const uint8_t*>(data);
    while (size) {
        ssize_t written = write(fd, bytes, size);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) {
            if (!written) errno = ENOSPC;
            return false;
        }
        bytes += written;
        size -= written;
    }
    return true;
}

bool sd_storage_sync_close(int fd)
{
    // Arduino File::flush and File::close discard the underlying error.
    int error = fsync(fd) == 0 ? 0 : errno;
    if (close(fd) != 0 && !error) error = errno;
    if (error) errno = error;
    return error == 0;
}
