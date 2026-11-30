#pragma once

// Internals shared by the ui-lvgl translation units. Not part of the UITask
// interface; only the ui-lvgl sources include this.

#include "UITask.h"
#include "../MyMesh.h"
#include "target.h"
#include <helpers/TxtDataHelpers.h>
#include <SPIFFS.h>
#include "ChatStore.h"
#include <helpers/ui/Sound.h>
#include "SettingsUI.h"

// theme
#define COL_BG       0x0A1020   // deep navy
#define COL_CARD     0x16233B   // panel/card
#define COL_ACCENT   0x58B4FF   // meshcore sky blue
#define COL_ACCENT_D 0x1F4E7A   // outgoing bubble
#define COL_TXT      0xE8ECF2
#define COL_MUTED    0x8FA3BF
#define COL_WARN     0xFFA030

// device name on the splash and About screens
#if defined(LILYGO_TDECK)
  #define UI_DEVICE_NAME "LilyGo T-Deck"
#else
  #define UI_DEVICE_NAME "Wio Tracker L2 Pro"
#endif

#ifdef HAS_PHYSICAL_KEYBOARD
  // Physical keys type into fields. The on-screen keyboards are still created
  // and shown/hidden as before (they carry the field and its OK/READY event),
  // but they take no space and draw nothing: see kbGhostAll() in UINav.cpp.
  #define KB_ON_SCREEN 0
  #define KB_HEIGHT    0
#else
  #define KB_ON_SCREEN 1
  #define KB_HEIGHT    160
#endif

// UI font: the icon glyphs the screens use, falling back to montserrat for text.
LV_FONT_DECLARE(fa_icons_14);

#define SYMBOL_TOWER     "\xEF\x94\x99"   /* U+F519 broadcast tower */
#define SYMBOL_ADDR_BOOK "\xEF\x8A\xB9"   /* U+F2B9 address book */

extern UITask* ui;   // singleton for LVGL callbacks
extern bool units_miles;

// UITask.cpp
int  prefReadInt(const char* path, int dflt);
void prefWriteInt(const char* path, int v);

// UIOverlays.cpp
void buildSplash();
void buildPolishOverlays();
void showNotifBanner(const uint8_t key[6], const char* from_name, const char* text);
void wizardOpen();
void aboutOpen();

// UIThread.cpp
bool threadOpen();
void qrLoad();
void qrEditorBuild();
void qrEditorOpen();

// UIContacts.cpp
void contactPathOpen(int contact_idx);

// UIRepeater.cpp
void repeaterStateLoad();
void repeaterScrShow();
void repeaterScrHide();
