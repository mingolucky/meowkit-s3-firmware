/**
 * @file SDMMC_Class.cpp
 * @brief Mount the SD card at the existing board clock with one slower retry.
 */
#include "SDMMC_Class.hpp"
#include "../config.h"
#include <Arduino.h>
#include "ff.h"
#include "diskio_impl.h"

static constexpr uint32_t kFreqTable[] = { 10000, 5000 };

/* ── Mount / Unmount ──────────────────────────────────────────── */

bool SDMMC_Class::begin(bool mode4bit)
{
    if (_mounted) return true;

    if (!SD_MMC.setPins(HAL_PIN_SD_CLK, HAL_PIN_SD_CMD, HAL_PIN_SD_D0)) return false;

    for (uint32_t frequency : kFreqTable) {
        if (_tryMount(frequency, mode4bit)) {
            Serial.printf("[SDMMC] Mounted at %u kHz (%s, %s)\n",
                          _freq_khz,
                          cardTypeStr(),
                          mode4bit ? "4-bit" : "1-bit");
            return true;
        }
    }

    Serial.println("[SDMMC] Mount failed at all frequencies");
    return false;
}

void SDMMC_Class::end()
{
    SD_MMC.end();
    _mounted  = false;
    _type     = CardType::NONE;
    _freq_khz = 0;
    _drive    = FF_DRV_NOT_USED;
}

/* ── Capacity ─────────────────────────────────────────────────── */

uint64_t SDMMC_Class::cardSize() const { return _mounted ? SD_MMC.cardSize() : 0; }

bool SDMMC_Class::volumeUsage(uint64_t& total, uint64_t& free) const
{
    if (!_mounted) return false;
    const char drive[] = {char('0' + _drive), ':', '\0'};
    FATFS* fs;
    DWORD clusters;
    if (f_getfree(drive, &clusters, &fs) != FR_OK || fs->n_fatent < 2 ||
        clusters > fs->n_fatent - 2)
        return false;
#if FF_MIN_SS != FF_MAX_SS
    const uint64_t cluster_size = (uint64_t)fs->csize * fs->ssize;
#else
    const uint64_t cluster_size = (uint64_t)fs->csize * FF_MIN_SS;
#endif
    total = (fs->n_fatent - 2) * cluster_size;
    free = clusters * cluster_size;
    return total != 0;
}

uint64_t SDMMC_Class::totalBytes() const
{
    uint64_t total, free;
    return volumeUsage(total, free) ? total : 0;
}

uint64_t SDMMC_Class::usedBytes() const
{
    uint64_t total, free;
    return volumeUsage(total, free) ? total - free : 0;
}

uint64_t SDMMC_Class::freeBytes() const
{
    uint64_t total, free;
    return volumeUsage(total, free) ? free : 0;
}

/* ── Mounted volume check ────────────────────────────────────── */

bool SDMMC_Class::isPresent()
{
    if (!_mounted || _drive == FF_DRV_NOT_USED) return false;
    // Opening the root may succeed from the FAT cache after the card is removed.
    alignas(4) uint8_t sector[512];
    return disk_read(_drive, sector, 0, 1) == RES_OK;
}

/* ── String helpers ───────────────────────────────────────────── */

const char* SDMMC_Class::cardTypeStr() const
{
    switch (_type) {
        case CardType::MMC:  return "MMC";
        case CardType::SD:   return "SD";
        case CardType::SDHC: return "SDHC";
        case CardType::SDXC: return "SDXC";
        default:             return "NONE";
    }
}

/* ── Private ──────────────────────────────────────────────────── */

bool SDMMC_Class::_tryMount(uint32_t freq_khz, bool mode4bit)
{
    // Arduino's mount allocates the next FatFs drive on this same thread.
    BYTE drive;
    if (ff_diskio_get_drive(&drive) != ESP_OK) return false;
    // The pinned Arduino core passes this value to host.max_freq_khz.
    bool ok = SD_MMC.begin("/sdcard", !mode4bit, false, freq_khz);
    if (!ok) return false;

    uint8_t ct = SD_MMC.cardType();
    if (ct == CARD_NONE) {
        SD_MMC.end();
        return false;
    }

    _mounted  = true;
    _drive    = drive;
    _freq_khz = freq_khz;
    _type     = _mapCardType(ct);
    return true;
}

SDMMC_Class::CardType SDMMC_Class::_mapCardType(uint8_t raw)
{
    switch (raw) {
        case CARD_MMC:  return CardType::MMC;
        case CARD_SD:   return CardType::SD;
        case CARD_SDHC: {
            /* SDHC ≤ 32 GB, SDXC > 32 GB — distinguish by size */
            uint64_t sz = SD_MMC.cardSize();
            return (sz > (uint64_t)32 * 1024 * 1024 * 1024) ? CardType::SDXC : CardType::SDHC;
        }
        default: return CardType::NONE;
    }
}
