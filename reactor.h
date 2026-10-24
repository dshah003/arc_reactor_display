// Arc Reactor state table.
//
// Inputs (Home Assistant actions, touch, timers) change this table.
// The display and ring only ever draw the winning state, so they never
// need to know where an event came from.

#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#include "esphome/core/color.h"

namespace reactor {

// Order is priority: the lowest number that is active wins.
enum State : int {
  ATTENTION = 0,
  DOOR,
  PIPELINE_FAILED,
  TASK_DONE,
  PIPELINE_PASSED,
  NOTIFY,
  WORKLOG,
  PIPELINE_RUNNING,
  LOAD,
  ALERT_COUNT,
  IDLE = ALERT_COUNT,
  ASLEEP,
};

struct Def {
  const char *name;
  uint32_t default_timeout_s;  // used when set_state is called with timeout_s <= 0
  bool tap_clears;             // a tap on the housing ends this state
  uint32_t rgb;                // 0 = follow the skin colour
  const char *symbol;          // glyph from LVGL's built-in symbol font
  const char *title;           // shown when set_state sends no text
  const char *subtitle;
  bool shows_value;            // the outer arc shows value as 0..100
};

static const Def DEFS[ALERT_COUNT] = {
    {"attention", 5, true, 0xFFA000, "\xEF\x83\xB3", "CLAUDE", "needs you", false},
    {"door", 20, true, 0xFFFFFF, "\xEF\x80\x95", "DOOR", "someone is here", false},
    {"pipeline_failed", 7200, true, 0xFF2020, "\xEF\x80\x8D", "PIPELINE", "failed", false},
    {"task_done", 3, false, 0x20E060, "\xEF\x80\x8C", "DONE", "", false},
    {"pipeline_passed", 3, false, 0x20E060, "\xEF\x80\x8C", "PIPELINE", "passed", false},
    {"notify", 2, false, 0x3B82F6, "\xEF\x83\xB3", "NOTICE", "", false},
    {"worklog", 2100, true, 0, "\xEF\x80\x8B", "WORK LOG", "", false},
    {"pipeline_running", 1800, false, 0x3B82F6, "\xEF\x80\xA1", "PIPELINE", "running", true},
    {"load", 60, false, 0, "\xEF\x83\xA7", "LOAD", "", true},
};

struct Slot {
  bool active = false;
  uint32_t start_ms = 0;
  uint32_t duration_ms = 0;
  std::string text;
  int value = 0;
};

static Slot slots[ALERT_COUNT];
static bool content_changed = false;  // an active state got new text or a new value

static const uint32_t SKINS[] = {0x00C8FF, 0xB4DCFF, 0xFF8C00};  // Cyan, Ice white, Amber

inline uint32_t skin_rgb(int index) {
  const int count = sizeof(SKINS) / sizeof(SKINS[0]);
  return SKINS[(index >= 0 && index < count) ? index : 0];
}

// ---- worklog: the previous work day's titles, parsed once when the state is set ----
//
// label is "open1|open2|open3~done1|done2|done3" and value is done * 100 + open.
// Titles live in fixed buffers so a redraw never allocates.

static const int WL_OPEN = 0;
static const int WL_DONE = 1;
static const int WL_COUNTS = 2;     // the view with no titles, only the counts
static const int WL_TITLES = 3;     // titles kept per section; extras are dropped
static const int WL_CHARS = 22;     // bytes kept per title before the "..."
static const uint32_t WL_VIEW_MS = 8000;

struct Worklog {
  char titles[2][WL_TITLES][WL_CHARS + 4];  // + "..." and the terminator
  int titles_in[2];                         // titles parsed per section
  int done;
  int open;
};

static Worklog worklog;

// Ends a title: drops trailing spaces and a cut-off UTF-8 sequence, then adds "..." if it was cut.
inline void wl_finish(char *t, int len, bool cut) {
  if (cut) {
    int lead = len - 1;
    while (lead > 0 && ((uint8_t) t[lead] & 0xC0) == 0x80)
      lead--;
    const uint8_t b = (uint8_t) t[lead];
    const int need = b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 1;
    if (lead + need > len)
      len = lead;
  }
  while (len > 0 && t[len - 1] == ' ')
    len--;
  if (cut && len > 0) {
    memcpy(t + len, "...", 3);
    len += 3;
  }
  t[len] = '\0';
}

inline void parse_worklog(const char *label, int value) {
  memset(&worklog, 0, sizeof(worklog));
  if (value < 0)
    value = 0;
  worklog.done = value / 100 > 99 ? 99 : value / 100;
  worklog.open = value % 100;

  int section = WL_OPEN, n = 0, len = 0;
  bool cut = false;
  // Closes the title being read. Empty titles are skipped, so "a||b" and "a|b|" give two.
  auto close = [&]() {
    if (n < WL_TITLES) {
      wl_finish(worklog.titles[section][n], len, cut);
      if (worklog.titles[section][n][0] != '\0')
        n++;
    }
    worklog.titles_in[section] = n;
    len = 0;
    cut = false;
  };
  for (const char *p = label ? label : ""; *p; p++) {
    const char c = *p;
    if (c == '~') {
      close();
      if (section == WL_OPEN) {
        section = WL_DONE;
        n = 0;
      }
      continue;
    }
    if (c == '|') {
      close();
      continue;
    }
    if (n >= WL_TITLES || (len == 0 && c == ' ') || (uint8_t) c < 0x20)
      continue;
    if (len < WL_CHARS)
      worklog.titles[section][n][len++] = c;
    else
      cut = true;
  }
  close();
}

// Which view shows, age_ms after the state came on screen: open and done alternate when both have titles.
inline int worklog_view(uint32_t age_ms) {
  const bool has_open = worklog.titles_in[WL_OPEN] > 0;
  const bool has_done = worklog.titles_in[WL_DONE] > 0;
  if (has_open && has_done)
    return (age_ms / WL_VIEW_MS) % 2 == 0 ? WL_OPEN : WL_DONE;
  return has_open ? WL_OPEN : has_done ? WL_DONE : WL_COUNTS;
}

// Title line 0..2 for a view. The counts view lists the counts, or says nothing was logged.
inline std::string worklog_line(int view, int line) {
  if (view == WL_OPEN || view == WL_DONE)
    return line < worklog.titles_in[view] ? std::string(worklog.titles[view][line]) : std::string();
  if (worklog.done == 0 && worklog.open == 0)
    return line == 1 ? std::string("No tasks logged") : std::string();
  if (line == 0)
    return std::to_string(worklog.done) + " done";
  if (line == 1)
    return std::to_string(worklog.open) + " open";
  return std::string();
}

inline std::string worklog_counts() {
  return std::to_string(worklog.done) + " done  " + std::to_string(worklog.open) + " open";
}

inline std::string worklog_tag(int view) { return view == WL_OPEN ? "OPEN" : view == WL_DONE ? "DONE" : ""; }

// Open uses the skin colour, done is green.
inline uint32_t worklog_rgb(int view, int skin) { return view == WL_DONE ? 0x20E060 : skin_rgb(skin); }

// The edge arc, 0..100: done / (done + open).
inline int worklog_progress() {
  const int total = worklog.done + worklog.open;
  return total > 0 ? (100 * worklog.done + total / 2) / total : 0;
}

inline int index_of(const char *name) {
  for (int i = 0; i < ALERT_COUNT; i++) {
    if (strcmp(DEFS[i].name, name) == 0)
      return i;
  }
  return -1;
}

// Activates a state. Returns false when the name is not in the table.
inline bool set(const char *name, int timeout_s, const char *text, int value, uint32_t now) {
  const int i = index_of(name);
  if (i < 0)
    return false;
  Slot &s = slots[i];
  s.active = true;
  s.start_ms = now;
  s.duration_ms = 1000u * (timeout_s > 0 ? (uint32_t) timeout_s : DEFS[i].default_timeout_s);
  s.text = text;
  s.value = value < 0 ? 0 : (value > 100 && DEFS[i].shows_value ? 100 : value);
  content_changed = true;
  if (i == WORKLOG)
    parse_worklog(text, value);
  // A pipeline result replaces the states it makes obsolete.
  if (i == PIPELINE_PASSED) {
    slots[PIPELINE_FAILED].active = false;
    slots[PIPELINE_RUNNING].active = false;
  }
  if (i == PIPELINE_FAILED)
    slots[PIPELINE_RUNNING].active = false;
  return true;
}

inline void clear_all() {
  for (auto &s : slots)
    s.active = false;
}

// Ends one state, or every alert when name is "all".
inline void clear(const char *name) {
  if (strcmp(name, "all") == 0) {
    clear_all();
    return;
  }
  const int i = index_of(name);
  if (i >= 0)
    slots[i].active = false;
}

// Ends states whose time is up. Unsigned subtraction keeps this correct
// when millis() wraps after 49 days.
inline void expire(uint32_t now) {
  for (auto &s : slots) {
    if (s.active && (now - s.start_ms) >= s.duration_ms)
      s.active = false;
  }
}

inline bool any_active() {
  for (const auto &s : slots) {
    if (s.active)
      return true;
  }
  return false;
}

// The highest-priority active alert, or -1 when there is none.
inline int top_alert() {
  for (int i = 0; i < ALERT_COUNT; i++) {
    if (slots[i].active)
      return i;
  }
  return -1;
}

// A tap on the housing: ends the top alert if it is one a tap may end.
inline bool acknowledge() {
  const int i = top_alert();
  if (i < 0 || !DEFS[i].tap_clears)
    return false;
  slots[i].active = false;
  return true;
}

inline bool is_alert(int state) { return state >= 0 && state < ALERT_COUNT; }

inline uint32_t rgb_of(int state, int skin) {
  if (is_alert(state) && DEFS[state].rgb != 0)
    return DEFS[state].rgb;
  return skin_rgb(skin);
}

inline std::string symbol_of(int state) { return is_alert(state) ? DEFS[state].symbol : ""; }

inline std::string title_of(int state) {
  if (!is_alert(state))
    return "";
  return slots[state].text.empty() ? std::string(DEFS[state].title) : slots[state].text;
}

inline std::string subtitle_of(int state) {
  if (!is_alert(state))
    return "";
  if (state == NOTIFY && slots[state].value > 0)
    return std::to_string(slots[state].value) + " new";
  if (DEFS[state].shows_value)
    return std::to_string(slots[state].value) + "%";
  return DEFS[state].subtitle;
}

// What the outer arc on the alert page shows, 0..100.
inline int arc_value_of(int state) {
  if (is_alert(state) && DEFS[state].shows_value)
    return slots[state].value;
  return 100;
}

inline int value_of(int state) { return is_alert(state) ? slots[state].value : 0; }

// ---- helpers for the ring effect ----

inline esphome::Color scaled(uint32_t rgb, float k) {
  if (k < 0.0f)
    k = 0.0f;
  if (k > 1.0f)
    k = 1.0f;
  return esphome::Color((uint8_t) (((rgb >> 16) & 0xFF) * k), (uint8_t) (((rgb >> 8) & 0xFF) * k),
                        (uint8_t) ((rgb & 0xFF) * k));
}

// 0..1..0 over one period, smooth at both ends.
inline float wave(uint32_t t_ms, uint32_t period_ms) {
  const float phase = (float) (t_ms % period_ms) / (float) period_ms;
  return 0.5f - 0.5f * cosf(phase * 6.2831853f);
}

// 0 until delay_ms, then rises linearly to 1 over dur_ms. Staggers the boot-up draw-in.
inline float ramp(uint32_t t_ms, uint32_t delay_ms, uint32_t dur_ms) {
  if (t_ms <= delay_ms)
    return 0.0f;
  const uint32_t into = t_ms - delay_ms;
  return into >= dur_ms ? 1.0f : (float) into / (float) dur_ms;
}

// Fast start, gentle stop: u in 0..1 in, 0..1 out. Lets the core motion settle to still.
inline float ease_out(float u) {
  if (u >= 1.0f)
    return 1.0f;
  const float r = 1.0f - u;
  return 1.0f - r * r * r;
}

// Brightness of pixel i for a comet whose head is at position head (in pixels).
inline float comet(int i, float head, int count, float tail) {
  float behind = head - (float) i;
  while (behind < 0.0f)
    behind += (float) count;
  while (behind >= (float) count)
    behind -= (float) count;
  return behind < tail ? 1.0f - behind / tail : 0.0f;
}

}  // namespace reactor
