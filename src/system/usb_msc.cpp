#include "usb_msc.h"
#include "sd_storage.h"
#include "../bsp/config.h"
#include <Arduino.h>
#include <USBMSC.h>
#include <atomic>
#include <freertos/semphr.h>

extern "C" {
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
}

// The constructor registers the MSC interface before Arduino starts USB.
static USBMSC s_msc;
static sdmmc_card_t s_card;
static StaticSemaphore_t s_io_lock_storage;
static SemaphoreHandle_t s_io_lock = nullptr;
static bool s_running = false;
static std::atomic<usb_msc_state_t> s_state{USB_MSC_OFF};
static std::atomic<uint32_t> s_session{0};
static std::atomic<unsigned long> s_bytes{0};
static constexpr uint32_t kSectorSize = 512;
alignas(4) static uint8_t s_sector[kSectorSize];

static int32_t transfer(uint32_t lba, uint32_t offset, void* buffer, uint32_t size, bool writing)
{
    const uint32_t session = s_session.load();
    if (s_state.load() != USB_MSC_SHARING ||
        xSemaphoreTake(s_io_lock, pdMS_TO_TICKS(1000)) != pdTRUE)
        return -1;

    int32_t result = -1;
    if (s_session.load() == session && s_state.load() == USB_MSC_SHARING && offset < kSectorSize &&
        lba < s_card.csd.capacity && (buffer || !size) && size <= INT32_MAX &&
        (uint64_t)offset + size <= ((uint64_t)s_card.csd.capacity - lba) * kSectorSize) {
        auto* data = static_cast<uint8_t*>(buffer);
        uint32_t remaining = size;
        while (remaining) {
            esp_err_t error;
            uint32_t count;
            if (!offset && remaining >= kSectorSize) {
                count = remaining / kSectorSize * kSectorSize;
                error = writing ? sdmmc_write_sectors(&s_card, data, lba, count / kSectorSize)
                                : sdmmc_read_sectors(&s_card, data, lba, count / kSectorSize);
            } else {
                // A partial write must preserve the other bytes in its sector.
                count = min(remaining, kSectorSize - offset);
                error = sdmmc_read_sectors(&s_card, s_sector, lba, 1);
                if (error == ESP_OK) {
                    if (writing) {
                        memcpy(s_sector + offset, data, count);
                        error = sdmmc_write_sectors(&s_card, s_sector, lba, 1);
                    } else {
                        memcpy(data, s_sector + offset, count);
                    }
                }
            }
            if (error != ESP_OK) {
                s_state.store(USB_MSC_ERROR);
                s_msc.mediaPresent(false);
                break;
            }
            remaining -= count;
            data += count;
            lba += (offset + count) / kSectorSize;
            offset = (offset + count) % kSectorSize;
        }
        if (!remaining) {
            s_bytes.fetch_add(size);
            result = (int32_t)size;
        }
    }
    xSemaphoreGive(s_io_lock);
    return result;
}

static int32_t read_cb(uint32_t lba, uint32_t offset, void* buffer, uint32_t size)
{
    return transfer(lba, offset, buffer, size, false);
}

static int32_t write_cb(uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t size)
{
    return transfer(lba, offset, buffer, size, true);
}

static bool start_stop_cb(uint8_t, bool start, bool eject)
{
    const uint32_t session = s_session.load();
    if (start || !eject || s_state.load() != USB_MSC_SHARING) return true;
    if (xSemaphoreTake(s_io_lock, pdMS_TO_TICKS(1000)) != pdTRUE) return false;
    auto expected = USB_MSC_SHARING;
    if (s_session.load() == session && s_state.compare_exchange_strong(expected, USB_MSC_HOST_EJECTED))
        s_msc.mediaPresent(false);
    xSemaphoreGive(s_io_lock);
    return true;
}

int usb_msc_enable(void)
{
    if (s_running) return 1;
    s_state.store(USB_MSC_OFF);
    if (!s_io_lock) {
        s_io_lock = xSemaphoreCreateMutexStatic(&s_io_lock_storage);
        if (!s_io_lock) return 0;
        s_msc.vendorID("MeowKit");
        s_msc.productID("SDCard");
        s_msc.productRevision("1.0");
        s_msc.onRead(read_cb);
        s_msc.onWrite(write_cb);
        s_msc.onStartStop(start_stop_cb);
    }

    const bool was_mounted = sd_storage_state() == SD_STORAGE_READY;
    if (!sd_storage_take_usb()) return 0;

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.max_freq_khz = SDMMC_FREQ_DEFAULT;
    host.slot = SDMMC_HOST_SLOT_1;
    host.flags = SDMMC_HOST_FLAG_1BIT;

    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.clk = (gpio_num_t)HAL_PIN_SD_CLK;
    slot.cmd = (gpio_num_t)HAL_PIN_SD_CMD;
    slot.d0 = (gpio_num_t)HAL_PIN_SD_D0;
    slot.width = 1;

    esp_err_t result = sdmmc_host_init();
    const bool host_ready = result == ESP_OK;
    if (result == ESP_OK) result = sdmmc_host_init_slot(host.slot, &slot);
    if (result == ESP_OK) result = sdmmc_card_init(&host, &s_card);
    if (result == ESP_OK && (!s_card.is_mem || s_card.csd.sector_size != kSectorSize ||
                             !s_msc.begin(s_card.csd.capacity, kSectorSize)))
        result = ESP_ERR_NOT_SUPPORTED;
    if (result != ESP_OK) {
        if (host_ready) sdmmc_host_deinit();
        sd_storage_return_usb(was_mounted);
        Serial.printf("[MSC] Start failed: %s\n", esp_err_to_name(result));
        return 0;
    }

    s_bytes.store(0);
    s_running = true;
    s_session.fetch_add(1);
    s_state.store(USB_MSC_SHARING);
    s_msc.mediaPresent(true);
    return 1;
}

void usb_msc_disable(void)
{
    if (!s_running) return;
    auto expected = USB_MSC_SHARING;
    s_state.compare_exchange_strong(expected, USB_MSC_STOPPING);
    if (xSemaphoreTake(s_io_lock, pdMS_TO_TICKS(20)) != pdTRUE) return;

    // Keep callback pointers installed while TinyUSB is running.
    s_msc.mediaPresent(false);
    sdmmc_host_deinit();
    s_running = false;
    if (s_state.load() == USB_MSC_STOPPING) s_state.store(USB_MSC_STOPPED);
    xSemaphoreGive(s_io_lock);
    sd_storage_return_usb(true);
}

int usb_msc_is_active(void) { return s_running; }
usb_msc_state_t usb_msc_get_state(void) { return s_state.load(); }
unsigned long usb_msc_bytes_transferred(void) { return s_bytes.load(); }
