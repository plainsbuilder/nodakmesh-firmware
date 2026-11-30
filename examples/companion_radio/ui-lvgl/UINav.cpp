// Trackball / keypad navigation: a keypad input device plus one focus group
// that is re-scoped to whatever is on top before every move.

#include "UINav.h"
#include "UICommon.h"

static lv_group_t* nav_group = NULL;
static lv_indev_t* nav_indev = NULL;
static lv_style_t focus_style;

// ---- keypad key queue (each key is reported pressed, then released) ----
static constexpr uint8_t KEY_QUEUE_LEN = 16;
static uint32_t key_queue[KEY_QUEUE_LEN];
static uint8_t key_head = 0, key_count = 0;
static uint32_t key_last = 0;
static bool key_down = false;

static void keyPush(uint32_t key) {
  if (key_count == KEY_QUEUE_LEN) return;   // full: drop rather than lag behind
  key_queue[(key_head + key_count) % KEY_QUEUE_LEN] = key;
  key_count++;
}

static void keypad_read_cb(lv_indev_t* indev, lv_indev_data_t* data) {
  (void) indev;
  if (key_down) {
    data->key = key_last;
    data->state = LV_INDEV_STATE_RELEASED;
    key_down = false;
    data->continue_reading = key_count > 0;
    return;
  }
  if (key_count > 0) {
    key_last = key_queue[key_head];
    key_head = (key_head + 1) % KEY_QUEUE_LEN;
    key_count--;
    data->key = key_last;
    data->state = LV_INDEV_STATE_PRESSED;
    key_down = true;
    data->continue_reading = true;   // deliver the release in the same pass
    return;
  }
  data->key = key_last;
  data->state = LV_INDEV_STATE_RELEASED;
}

// ---- which widgets the trackball can land on ----
static bool isInteractive(lv_obj_t* obj) {
  if (!lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE)) return false;
  if (lv_obj_has_state(obj, LV_STATE_DISABLED)) return false;
  if (lv_obj_get_width(obj) <= 0 || lv_obj_get_height(obj) <= 0) return false;
  static const lv_obj_class_t* const widgets[] = {
    &lv_button_class, &lv_textarea_class, &lv_checkbox_class, &lv_switch_class,
    &lv_slider_class, &lv_dropdown_class, &lv_roller_class,
  };
  for (const lv_obj_class_t* cls : widgets) {
    if (lv_obj_has_class(obj, cls)) return true;
  }
  // plain objects the UI made tappable (cards, settings rows...)
  return lv_obj_get_event_count(obj) > 0;
}

static constexpr uint16_t MAX_TARGETS = 160;
struct Targets {
  lv_obj_t* items[MAX_TARGETS];
  uint16_t count = 0;
};

static void collect(lv_obj_t* obj, Targets& out, bool include_self);

// a tabview contributes its tab bar and only the tab that's showing
static void collectTabview(lv_obj_t* tv, Targets& out) {
  lv_obj_t* content = lv_tabview_get_content(tv);
  uint32_t n = lv_obj_get_child_count(tv);
  for (uint32_t i = 0; i < n; i++) {
    lv_obj_t* child = lv_obj_get_child(tv, i);
    if (child == content) {
      lv_obj_t* page = lv_obj_get_child(content, lv_tabview_get_tab_active(tv));
      if (page != NULL) collect(page, out, false);
    } else {
      collect(child, out, true);
    }
  }
}

static void collect(lv_obj_t* obj, Targets& out, bool include_self) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
  if (lv_obj_check_type(obj, &lv_keyboard_class)) return;   // on-screen keys never take focus
  bool is_tabview = lv_obj_check_type(obj, &lv_tabview_class);
  // a tabview has a change handler but is only a container: its tabs and
  // page contents are the targets
  if (include_self && !is_tabview && out.count < MAX_TARGETS && isInteractive(obj)) {
    out.items[out.count++] = obj;
  }
  if (is_tabview) {
    collectTabview(obj, out);
    return;
  }
  uint32_t n = lv_obj_get_child_count(obj);
  for (uint32_t i = 0; i < n; i++) collect(lv_obj_get_child(obj, i), out, true);
}

// big enough to be a screen/panel rather than a toast or banner
static bool isPanel(lv_obj_t* obj) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return false;
  int32_t area = lv_obj_get_width(obj) * lv_obj_get_height(obj);
  int32_t screen = lv_display_get_horizontal_resolution(NULL) * lv_display_get_vertical_resolution(NULL);
  return area * 2 >= screen;
}

// topmost visible panel that has something to focus: top-layer overlays
// first, then full-screen panels over the tabview, then the tabview itself
static lv_obj_t* findRoot(Targets& out) {
  lv_obj_t* layers[] = { lv_layer_top(), lv_screen_active() };
  for (lv_obj_t* layer : layers) {
    for (int32_t i = (int32_t) lv_obj_get_child_count(layer) - 1; i >= 0; i--) {
      lv_obj_t* child = lv_obj_get_child(layer, i);
      if (!isPanel(child)) continue;
      out.count = 0;
      collect(child, out, true);
      if (out.count > 0) return child;
    }
  }
  out.count = 0;
  collect(lv_screen_active(), out, false);
  return lv_screen_active();
}

lv_obj_t* navRoot() {
  static Targets scratch;
  return findRoot(scratch);
}

static void styleForFocus(lv_obj_t* obj) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_USER_4)) return;   // already styled
  lv_obj_add_flag(obj, LV_OBJ_FLAG_USER_4);
  lv_obj_add_style(obj, &focus_style, LV_STATE_FOCUS_KEY);
  lv_obj_add_flag(obj, LV_OBJ_FLAG_SCROLL_ON_FOCUS);   // lists follow the focus
}

// Focus changes made here (not by a keypad key) only get LV_STATE_FOCUSED
// from LVGL; add FOCUS_KEY so the outline shows. LVGL clears both on defocus.
static void showFocusRing() {
  lv_obj_t* f = lv_group_get_focused(nav_group);
  if (f != NULL) lv_obj_add_state(f, LV_STATE_FOCUS_KEY);
}

static int32_t groupIndexOf(lv_obj_t* obj) {
  if (obj == NULL) return -1;
  uint32_t n = lv_group_get_obj_count(nav_group);
  for (uint32_t i = 0; i < n; i++) {
    if (lv_group_get_obj_by_index(nav_group, i) == obj) return (int32_t) i;
  }
  return -1;
}

// Re-scope the group to what's on screen. Returns true when a different
// panel came up and the focus went to its first item, so a pending move or
// click shouldn't also be applied to it unseen.
static bool navSync() {
  static Targets now;
  static lv_obj_t* last_root = NULL;
  lv_obj_update_layout(lv_layer_top());       // sizes of just-created widgets
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t* root = findRoot(now);

  bool same = lv_group_get_obj_count(nav_group) == now.count;
  for (uint16_t i = 0; same && i < now.count; i++) {
    same = lv_group_get_obj_by_index(nav_group, i) == now.items[i];
  }
  bool new_panel = root != last_root;
  last_root = root;
  if (same) return false;

  lv_obj_t* prev = lv_group_get_focused(nav_group);
  int32_t prev_idx = groupIndexOf(prev);
  lv_group_remove_all_objs(nav_group);
  bool kept = false;
  for (uint16_t i = 0; i < now.count; i++) {
    styleForFocus(now.items[i]);
    lv_group_add_obj(nav_group, now.items[i]);   // first one added takes focus
    if (now.items[i] == prev) kept = true;
  }
  if (now.count == 0) return false;

  if (kept) {
    lv_group_focus_obj(prev);
  } else if (!new_panel && prev_idx >= 0) {
    // same panel, focused widget went away (list refreshed, button disabled):
    // stay at the same position rather than jumping back to the top
    uint16_t idx = prev_idx < (int32_t) now.count ? (uint16_t) prev_idx : now.count - 1;
    lv_group_focus_obj(now.items[idx]);
  }
  showFocusRing();
  return new_panel && !kept;
}

void navBegin() {
  lv_style_init(&focus_style);
  lv_style_set_outline_width(&focus_style, 2);
  lv_style_set_outline_color(&focus_style, lv_color_hex(COL_ACCENT));
  lv_style_set_outline_opa(&focus_style, LV_OPA_COVER);
  lv_style_set_outline_pad(&focus_style, 1);

  nav_group = lv_group_create();
  lv_group_set_wrap(nav_group, true);

  nav_indev = lv_indev_create();
  lv_indev_set_type(nav_indev, LV_INDEV_TYPE_KEYPAD);
  lv_indev_set_read_cb(nav_indev, keypad_read_cb);
  lv_indev_set_group(nav_indev, nav_group);
}

void navAction(nav::Action a) {
  if (nav_group == NULL || a == nav::Action::None) return;
  bool moved = navSync();
  if (lv_group_get_obj_count(nav_group) == 0) return;
  switch (a) {
    case nav::Action::FocusPrev:
      if (!moved) keyPush(LV_KEY_PREV);   // fresh scope: the first item is focused already
      break;
    case nav::Action::FocusNext:
      if (!moved) keyPush(LV_KEY_NEXT);
      break;
    case nav::Action::KeyUp:    keyPush(LV_KEY_UP); break;
    case nav::Action::KeyDown:  keyPush(LV_KEY_DOWN); break;
    case nav::Action::KeyLeft:  keyPush(LV_KEY_LEFT); break;
    case nav::Action::KeyRight: keyPush(LV_KEY_RIGHT); break;
    default: break;
  }
}

void navSelect() {
  if (nav_group == NULL) return;
  if (navSync()) return;   // new panel: this click just shows where the focus is
  if (lv_group_get_focused(nav_group) != NULL) keyPush(LV_KEY_ENTER);
}

lv_obj_t* navFocused() {
  return nav_group != NULL ? lv_group_get_focused(nav_group) : NULL;
}

void navFocusObj(lv_obj_t* obj) {
  if (nav_group == NULL || obj == NULL) return;
  navSync();
  if (lv_obj_get_group(obj) == nav_group) {
    lv_group_focus_obj(obj);
    showFocusRing();
  }
}

nav::Focus navFocusKind() {
  lv_obj_t* obj = navFocused();
  if (obj == NULL) return nav::Focus::Other;
  if (lv_obj_has_class(obj, &lv_textarea_class)) return nav::Focus::Text;
  if (lv_obj_has_class(obj, &lv_slider_class)) return nav::Focus::Slider;
  if (lv_obj_has_class(obj, &lv_roller_class)) return nav::Focus::OpenList;
  if (lv_obj_has_class(obj, &lv_dropdown_class) && lv_dropdown_is_open(obj)) return nav::Focus::OpenList;
  return nav::Focus::Other;
}

lv_obj_t* navFirstTextarea(lv_obj_t* root) {
  if (root == NULL) return NULL;
  lv_obj_t* found = NULL;
  lv_obj_tree_walk(root, [](lv_obj_t* obj, void* user) -> lv_obj_tree_walk_res_t {
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
    if (lv_obj_check_type(obj, &lv_keyboard_class)) return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
    if (lv_obj_has_class(obj, &lv_textarea_class)) {
      *(lv_obj_t**) user = obj;
      return LV_OBJ_TREE_WALK_END;
    }
    return LV_OBJ_TREE_WALK_NEXT;
  }, &found);
  return found;
}

void kbGhostAll() {
#if !KB_ON_SCREEN
  auto ghost = [](lv_obj_t* obj, void* user) -> lv_obj_tree_walk_res_t {
    (void) user;
    if (!lv_obj_check_type(obj, &lv_keyboard_class)) return LV_OBJ_TREE_WALK_NEXT;
    lv_obj_set_height(obj, 0);
    lv_obj_set_style_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
  };
  lv_obj_tree_walk(lv_layer_top(), ghost, NULL);
  lv_obj_tree_walk(lv_screen_active(), ghost, NULL);
#endif
}
