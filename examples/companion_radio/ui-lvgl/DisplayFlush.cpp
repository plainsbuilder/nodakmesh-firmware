#include "DisplayFlush.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>

#ifndef UI_DRAW_BUF_LINES
  #ifdef UI_FAST_FLUSH
    #define UI_DRAW_BUF_LINES 40   // internal RAM is scarcer than PSRAM
  #else
    #define UI_DRAW_BUF_LINES 60
  #endif
#endif

#ifdef UI_PERF_BENCH
uint32_t perf_flush_us = 0;
#endif

static lgfx::LGFX_Device* s_gfx = NULL;
static bool s_use_dma = false;   // buffers are DMA-capable: async flush

void displayBusRelease() {
  if (s_gfx == NULL || s_gfx->getStartCount() == 0) return;
  s_gfx->waitDMA();
  while (s_gfx->getStartCount() > 0) s_gfx->endWrite();
}

static void flushBlocking(lgfx::LGFX_Device* gfx, const lv_area_t* area, uint8_t* px_map) {
  int32_t w = lv_area_get_width(area);
  int32_t h = lv_area_get_height(area);
  gfx->startWrite();
  gfx->setAddrWindow(area->x1, area->y1, w, h);
  gfx->pushPixels((uint16_t*) px_map, (uint32_t) (w * h), true /* swap bytes */);
  gfx->endWrite();
}

// Starts the DMA and returns; LovyanGFX waits for the previous chunk's DMA
// before starting the next, and LVGL alternates between the two buffers, so
// a buffer is never redrawn while it is still being sent.
static void flushDma(lgfx::LGFX_Device* gfx, const lv_area_t* area, uint8_t* px_map) {
  int32_t w = lv_area_get_width(area);
  int32_t h = lv_area_get_height(area);
  lv_draw_sw_rgb565_swap(px_map, (uint32_t) (w * h));   // panel order: no per-pixel convert
  if (gfx->getStartCount() == 0) gfx->startWrite();     // held until the refresh ends
  gfx->pushImageDMA(area->x1, area->y1, w, h, (const lgfx::swap565_t*) px_map);
}

static void lv_flush_cb(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
#ifdef UI_PERF_BENCH
  uint32_t t0 = micros();
#endif
  auto gfx = (lgfx::LGFX_Device*) lv_display_get_user_data(disp);
  if (s_use_dma) flushDma(gfx, area, px_map);
  else flushBlocking(gfx, area, px_map);
#ifdef UI_PERF_BENCH
  perf_flush_us += micros() - t0;
#endif
  lv_display_flush_ready(disp);
}

static void refr_ready_cb(lv_event_t* e) {
  displayBusRelease();   // radio / SD / input callbacks run after this
}

#ifdef UI_FAST_FLUSH
// LVGL reads map tiles from the SD card (same SPI bus) while rendering, so
// every call into the 'A:' file driver first lets the screen DMA finish and
// hands the bus back.
static lv_fs_drv_t s_fs_orig;

static void* fsOpen(lv_fs_drv_t* d, const char* path, lv_fs_mode_t mode) {
  displayBusRelease();
  return s_fs_orig.open_cb(d, path, mode);
}
static lv_fs_res_t fsClose(lv_fs_drv_t* d, void* f) {
  displayBusRelease();
  return s_fs_orig.close_cb(d, f);
}
static lv_fs_res_t fsRead(lv_fs_drv_t* d, void* f, void* buf, uint32_t btr, uint32_t* br) {
  displayBusRelease();
  return s_fs_orig.read_cb(d, f, buf, btr, br);
}
static lv_fs_res_t fsWrite(lv_fs_drv_t* d, void* f, const void* buf, uint32_t btw, uint32_t* bw) {
  displayBusRelease();
  return s_fs_orig.write_cb(d, f, buf, btw, bw);
}
static lv_fs_res_t fsSeek(lv_fs_drv_t* d, void* f, uint32_t pos, lv_fs_whence_t whence) {
  displayBusRelease();
  return s_fs_orig.seek_cb(d, f, pos, whence);
}
static lv_fs_res_t fsTell(lv_fs_drv_t* d, void* f, uint32_t* pos) {
  displayBusRelease();
  return s_fs_orig.tell_cb(d, f, pos);
}
static void* fsDirOpen(lv_fs_drv_t* d, const char* path) {
  displayBusRelease();
  return s_fs_orig.dir_open_cb(d, path);
}
static lv_fs_res_t fsDirRead(lv_fs_drv_t* d, void* dir, char* fn, uint32_t len) {
  displayBusRelease();
  return s_fs_orig.dir_read_cb(d, dir, fn, len);
}
static lv_fs_res_t fsDirClose(lv_fs_drv_t* d, void* dir) {
  displayBusRelease();
  return s_fs_orig.dir_close_cb(d, dir);
}

// Returns false if the driver is missing or has a callback we can't wrap;
// the caller then keeps the blocking flush.
static bool guardSdDriver() {
  lv_fs_drv_t* drv = lv_fs_get_drv('A');
  if (drv == NULL) return false;
  if (!drv->open_cb || !drv->close_cb || !drv->read_cb || !drv->seek_cb || !drv->tell_cb) return false;
  s_fs_orig = *drv;
  drv->open_cb = fsOpen;
  drv->close_cb = fsClose;
  drv->read_cb = fsRead;
  drv->seek_cb = fsSeek;
  drv->tell_cb = fsTell;
  if (drv->write_cb) drv->write_cb = fsWrite;
  if (drv->dir_open_cb) drv->dir_open_cb = fsDirOpen;
  if (drv->dir_read_cb) drv->dir_read_cb = fsDirRead;
  if (drv->dir_close_cb) drv->dir_close_cb = fsDirClose;
  return true;
}
#endif

static void allocBuffers(uint32_t buf_sz, uint8_t** buf1, uint8_t** buf2) {
#ifdef UI_FAST_FLUSH
  *buf1 = (uint8_t*) heap_caps_malloc(buf_sz, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  *buf2 = (uint8_t*) heap_caps_malloc(buf_sz, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (*buf1 != NULL && *buf2 != NULL) return;
  Serial.println("display: no internal DMA RAM for draw buffers, using PSRAM");
  heap_caps_free(*buf1);
  heap_caps_free(*buf2);
#endif
  *buf1 = (uint8_t*) heap_caps_malloc(buf_sz, MALLOC_CAP_SPIRAM);
  *buf2 = (uint8_t*) heap_caps_malloc(buf_sz, MALLOC_CAP_SPIRAM);
  if (*buf1 == NULL) {   // PSRAM exhausted: fall back to internal RAM, single buffer
    heap_caps_free(*buf2);
    *buf1 = (uint8_t*) heap_caps_malloc(buf_sz, MALLOC_CAP_8BIT);
    *buf2 = NULL;
  }
}

void displayFlushBegin(lv_display_t* disp, lgfx::LGFX_Device* gfx) {
  s_gfx = gfx;
  lv_display_set_user_data(disp, gfx);
  lv_display_set_flush_cb(disp, lv_flush_cb);

  const uint32_t buf_sz = 320 * UI_DRAW_BUF_LINES * 2;
  uint8_t* buf1 = NULL;
  uint8_t* buf2 = NULL;
  allocBuffers(buf_sz, &buf1, &buf2);
  if (buf1 == NULL) {
    Serial.println("FATAL: no memory for LVGL framebuffers");
    while (true) { delay(1000); }   // halt visibly rather than crash on flush
  }

#ifdef UI_FAST_FLUSH
  bool dma_ok = buf2 != NULL && esp_ptr_dma_capable(buf1) && esp_ptr_dma_capable(buf2);
  s_use_dma = dma_ok && guardSdDriver();
#endif
  lv_display_add_event_cb(disp, refr_ready_cb, LV_EVENT_REFR_READY, NULL);
  lv_display_set_buffers(disp, buf1, buf2, buf_sz, LV_DISPLAY_RENDER_MODE_PARTIAL);
}
