#pragma once

// Trackball / keypad navigation for boards without (only) a touchscreen.
// A keypad input device drives an LVGL focus group that always holds the
// interactive widgets of whatever is on top: an overlay, a full-screen
// panel, or the active tab.

#include <lvgl.h>
#include "NavInput.h"

// create the keypad input device and its focus group (after lv_init)
void navBegin();

// queue a navigation action; the focus group is refreshed first
void navAction(nav::Action a);

// queue ENTER for the focused widget (select / toggle / open)
void navSelect();

// the widget the trackball has focused, or NULL
lv_obj_t* navFocused();

// move the focus to `obj` (it must be on the panel that's showing)
void navFocusObj(lv_obj_t* obj);

// how the focused widget treats left/right/up/down
nav::Focus navFocusKind();

// the panel navigation is scoped to right now (overlay, panel or active tab)
lv_obj_t* navRoot();

// first visible text field inside `root`, or NULL
lv_obj_t* navFirstTextarea(lv_obj_t* root);

// physical-keyboard builds: make every on-screen keyboard take no space and
// draw nothing (call once the UI is built)
void kbGhostAll();
