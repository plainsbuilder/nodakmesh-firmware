#pragma once

// LVGL draw buffers and flush to the LovyanGFX panel.
//
// With UI_FAST_FLUSH the draw buffers live in internal DMA-capable RAM and
// each chunk goes to the panel by DMA, so LVGL renders the next chunk while
// the previous one is still on the wire. The panel shares its SPI bus with
// the radio and the SD card, so the bus is handed back (DMA finished,
// transaction closed) at the end of every refresh and before LVGL touches
// the SD card mid-render (map tiles).
//
// Without it: PSRAM buffers, blocking flush (the original behaviour).

#include <lvgl.h>
#ifndef LGFX_USE_V1
  #define LGFX_USE_V1
#endif
#include <LovyanGFX.hpp>

// Allocates the draw buffers and installs the flush callback. Halts with a
// serial message if no buffer memory is left.
void displayFlushBegin(lv_display_t* disp, lgfx::LGFX_Device* gfx);

// Waits for any screen DMA and releases the shared SPI bus. Safe to call
// any time; a no-op when the display isn't holding the bus.
void displayBusRelease();

#ifdef UI_PERF_BENCH
extern uint32_t perf_flush_us;   // time spent inside flush callbacks
#endif
