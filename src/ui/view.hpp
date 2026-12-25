// SPDX-License-Identifier: MPL-2.0
/* What one screen shows, as plain text and numbers: Screens fills it, the
 * painter draws it. No LVGL, so the screens are tested without a display.
 * Zeroed before it is filled: two equal screens are equal bytes. */
#ifndef GRIP_UI_VIEW_HPP
#define GRIP_UI_VIEW_HPP

#include <stdint.h>

#include "core/meter.hpp"

namespace grip {

enum PageKind { kLivePage, kBestPage, kCheckPage, kSettingsPage, kHistoryPage };
enum Tone { kPlain, kMuted, kAccent, kGood, kWarn, kBad };

static const unsigned kButtons = 4;
static const unsigned kSettingRows = 8;
static const unsigned kCheckRows = 6;
static const unsigned kHistoryRows = 5;

struct ViewLine {
  char label[24];
  char value[32];
  uint8_t tone;
};

struct ViewDot {
  int16_t x, y;  // thousandths of the outer ring's radius; right and down
};

struct ViewLive {
  char total[8];
  char word[24], more[32], speed[16];
  uint8_t labels;  // what each direction stands for, in words around the circle
  uint8_t has_dot;
  ViewDot dot;
  uint16_t trail_count;
  ViewDot trail[Session::kTrail];
  uint16_t outline_count;  // 0: not enough of it yet
  ViewDot outline[Session::kWays + 1];
  int16_t mark[kBests];  // how far out, in thousandths of the radius; 0 none
  char best[kBests][12];
  int16_t fill[kBests];  // thousandths
  char ring[8];          // what the outer ring stands for
};

struct ViewGauge {
  char title[24], value[8], line[2][32];
  int16_t fill;
  uint8_t warm;  // in the accent color, not blue
};

struct ViewSession {
  char when[24], corner[12], braking[8], launch[8], minutes[12];
  uint8_t checked[3];  // the corner, braking and launch count for all time
};

struct View {
  uint8_t page;  // PageKind
  uint8_t accent;
  char status[40];
  uint8_t status_tone;
  char footer[64], keys[24];
  uint8_t button_count;
  char buttons[kButtons][20];
  uint8_t idle[kButtons];  // 1: a press does nothing just now
  int8_t chosen;           // a button that is switched on; -1 none
  int8_t focus;            // among the buttons or, in Settings, the rows
  ViewLive live;
  ViewGauge gauges[3];
  ViewLine lines[kSettingRows];  // Sensor check: what the car sends. Settings: the rows
  ViewLine checks[3];            // Sensor check
  uint8_t row_count;
  ViewSession rows[kHistoryRows];
  char note_title[32], note[220];
};

}  // namespace grip

#endif
