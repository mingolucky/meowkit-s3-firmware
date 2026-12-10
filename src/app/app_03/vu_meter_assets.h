#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
extern const uint8_t vu_meter_bg_png[];
extern const uint8_t vu_meter_needle_png[];
extern const uint8_t vu_meter_mask_png[];
#ifdef __cplusplus
}
#endif

static constexpr size_t vu_meter_bg_png_len = 95629u;
static constexpr size_t vu_meter_needle_png_len = 12913u;
static constexpr size_t vu_meter_mask_png_len = 5505u;
