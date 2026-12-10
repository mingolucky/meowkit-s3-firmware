/**
 * @file SDMMC_Class.hpp
 * @brief BSP SDMMC lifecycle at 10 MHz with a 5 MHz fallback.
 *
 * Usage:
 *   devices.sd.begin();
 *   if (devices.sd.isReady()) { ... }
 *   devices.sd.isPresent();    // hot-plug probe (reads a physical sector)
 */
#pragma once
#include <SD_MMC.h>
#include <stdint.h>

class SDMMC_Class {
public:
    enum class CardType { NONE, MMC, SD, SDHC, SDXC };

    /* ── Mount / Unmount ─────────────────────────────────────── */

    /**
     * Mount SD card with automatic frequency fallback.
     * @param mode4bit  Use 4-bit bus (faster, needs D1-D3 wired). Default: false (1-bit).
     * @return true if mounted at any frequency.
     */
    bool begin(bool mode4bit = false);

    /** Unmount and release the SD_MMC driver. */
    void end();

    /* ── State ───────────────────────────────────────────────── */

    bool     isReady()      const { return _mounted; }
    CardType cardType()     const { return _type; }
    uint32_t freqKHz()      const { return _freq_khz; }
    const char* cardTypeStr() const;

    /* ── Capacity (valid after begin()) ─────────────────────── */
    uint64_t cardSize()    const;
    uint64_t totalBytes()  const;
    uint64_t usedBytes()   const;
    uint64_t freeBytes()   const;
    bool volumeUsage(uint64_t& total, uint64_t& free) const;

    /**
     * Check whether the mounted card still responds to a physical sector read.
     */
    bool isPresent();

private:
    bool     _mounted   = false;
    CardType _type      = CardType::NONE;
    uint32_t _freq_khz  = 0;
    uint8_t  _drive     = 0xff;

    bool _tryMount(uint32_t freq_khz, bool mode4bit);
    CardType _mapCardType(uint8_t raw);
};
