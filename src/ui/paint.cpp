// SPDX-License-Identifier: MPL-2.0
#include "ui/paint.hpp"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nbt/ui/draw.hpp"
#include "nbt/ui/fonts.hpp"
#include "store/memory.hpp"

namespace grip {
namespace {

using nbt::ui::Fonts;
namespace draw = nbt::ui::draw;

const uint32_t kBg = 0x0d1013, kPanel = 0x1a1f23, kDial = 0x14191c, kField = 0x23292e,
               kStroke = 0x3f484f, kWhite = 0xeff3f7, kGrey = 0xa6b0b9, kCyan = 0x74cdef,
               kGreen = 0x9ee0a3, kAmber = 0xffb454, kRed = 0xef7777, kOutline = 0x4d8aa1,
               kIdle = 0x6b757d;
const lv_text_align_t kLeft = LV_TEXT_ALIGN_LEFT, kRight = LV_TEXT_ALIGN_RIGHT,
                      kCenter = LV_TEXT_ALIGN_CENTER;

struct Box {
  int x, y, w, h;
  bool has(double px, double py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// Where a finger can land, on the 1280 x 480 layout.
Box button_box(unsigned i, unsigned count) {
  const int n = std::max<int>(static_cast<int>(count), 4), step = 1220 / n;
  const Box b = {36 + step * static_cast<int>(i), 374, step - 12, 47};
  return b;
}
Box setting_box(unsigned i) {
  const Box b = {44, 66 + 44 * static_cast<int>(i), 752, 42};
  return b;
}

/* MEthanol's scaling: one factor, but the full height on a panel that is
 * less wide than the layout. */
struct Fit {
  double x, y;
  int ox, oy;
  bool compact;
  Fit(int width, int height) {
    const double sx = width / 1280.0, sy = height / 480.0;
    x = std::min(sx, sy);
    compact = width >= height && width * 10 < height * 24;
    y = compact ? sy : x;
    ox = (width - static_cast<int>(1280 * x)) / 2;
    oy = (height - static_cast<int>(480 * y)) / 2;
  }
  int px(double v) const { return static_cast<int>(v * x + 0.5); }
  int py(double v) const { return static_cast<int>(v * y + 0.5); }
};

Fonts fonts_for(const Fit& fit, const Fonts& given) {
  if (!fit.compact) return given;
  const Fonts small = nbt::ui::fonts(nbt::ui::language(), 1),
              large = nbt::ui::fonts(nbt::ui::language(), 2);
  Fonts out = small;
  out.line = small.item;
  out.item = small.title;
  out.title = large.item;
  out.code = small.code;
  return out;
}

lv_area_t area_of(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

/* Lines, rings and discs in one drawing call. */
class Pen {
 public:
  explicit Pen(lv_event_t* e)
      : layer_(lv_event_get_layer(e)), obj_(lv_event_get_current_target_obj(e)) {}
  void line(double x1, double y1, double x2, double y2, double width, uint32_t color) {
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.base.obj = obj_;
    d.color = lv_color_hex(color);
    d.width = size(width);
    d.round_start = d.round_end = width > 2;
    d.p1.x = static_cast<lv_value_precise_t>(x1);
    d.p1.y = static_cast<lv_value_precise_t>(y1);
    d.p2.x = static_cast<lv_value_precise_t>(x2);
    d.p2.y = static_cast<lv_value_precise_t>(y2);
    lv_draw_line(layer_, &d);
  }
  void ring(double x, double y, double radius, double width, uint32_t color) {
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.base.obj = obj_;
    d.color = lv_color_hex(color);
    d.width = size(width);
    d.center.x = round_(x);
    d.center.y = round_(y);
    d.radius = static_cast<uint16_t>(size(radius));
    d.start_angle = 0;
    d.end_angle = 360;
    lv_draw_arc(layer_, &d);
  }
  void disc(double x, double y, double radius, uint32_t color, lv_opa_t opa = LV_OPA_COVER) {
    const int r = size(radius);
    const lv_area_t a = {round_(x) - r, round_(y) - r, round_(x) + r, round_(y) + r};
    fill(a, r, color, opa);
  }
  void fill(const lv_area_t& a, int radius, uint32_t color, lv_opa_t opa = LV_OPA_COVER) {
    lv_draw_fill_dsc_t d;
    lv_draw_fill_dsc_init(&d);
    d.base.obj = obj_;
    d.color = lv_color_hex(color);
    d.opa = opa;
    d.radius = radius;
    lv_draw_fill(layer_, &d, &a);
  }

 private:
  static int round_(double v) { return static_cast<int>(floor(v + 0.5)); }
  static int size(double v) { return std::max(round_(v), 1); }
  lv_layer_t* layer_;
  lv_obj_t* obj_;
};

/* Grip Map's own mark, the one of release/icon.png: the circle, its cross and
 * the dot in a right turn, on the orange tile. */
const Box kLogo = {36, 9, 34, 34};
void paint_logo(lv_event_t* e) {
  const lv_area_t a = area_of(lv_event_get_current_target_obj(e));
  const double u = (a.x2 - a.x1 + 1) / 34.0, x = a.x1 + 17 * u, y = a.y1 + 17 * u;
  Pen pen(e);
  pen.fill(a, static_cast<int>(6 * u + 0.5), 0xe05a13);
  pen.line(x, a.y1 + 4 * u, x, a.y2 - 4 * u, 2 * u, kWhite);
  pen.line(a.x1 + 4 * u, y, a.x2 - 4 * u, y, 2 * u, kWhite);
  pen.ring(x, y, 12 * u, 3 * u, kWhite);
  pen.disc(x + 5 * u, y - 5 * u, 5 * u, 0xe05a13);
  pen.disc(x + 5 * u, y - 5 * u, 3 * u, kWhite);
}

struct Dial {
  const ViewLive* live;
  uint32_t accent;
};
const Box kDialBox = {480, 62, 296, 296};
const int kRadius = 126, kLabelledRadius = 108;  // smaller where words go around it

/* The rings, where the car has been, the strongest of each kind and now. */
void paint_dial(lv_event_t* e) {
  const Dial& dial = *static_cast<const Dial*>(lv_event_get_user_data(e));
  const ViewLive& v = *dial.live;
  const lv_area_t a = area_of(lv_event_get_current_target_obj(e));
  const double u = (a.x2 - a.x1 + 1) / static_cast<double>(kDialBox.w);
  const double x = (a.x1 + a.x2) / 2.0, y = (a.y1 + a.y2) / 2.0,
               r = (v.labels ? kLabelledRadius : kRadius) * u;
  Pen pen(e);
  pen.disc(x, y, r, kDial);
  for (int i = 1; i <= 3; ++i) pen.ring(x, y, r * i / 3, 2 * u, kStroke);
  pen.line(x - r, y, x + r, y, 2 * u, kStroke);
  pen.line(x, y - r, x, y + r, 2 * u, kStroke);
  for (unsigned i = 0; i < v.outline_count; ++i) {
    const ViewDot &p = v.outline[i], &q = v.outline[(i + 1) % v.outline_count];
    pen.line(x + r * p.x / 1000.0, y + r * p.y / 1000.0, x + r * q.x / 1000.0, y + r * q.y / 1000.0,
             2 * u, kOutline);
  }
  for (unsigned i = 0; i < v.trail_count; ++i) {
    // Under a newer dot in the same place nobody sees it.
    if (i + 1 < v.trail_count && abs(v.trail[i].x - v.trail[i + 1].x) <= 4 &&
        abs(v.trail[i].y - v.trail[i + 1].y) <= 4)
      continue;
    const double age = (i + 1.0) / v.trail_count;
    pen.disc(x + r * v.trail[i].x / 1000, y + r * v.trail[i].y / 1000, 2.6 * u, dial.accent,
             static_cast<lv_opa_t>(40 + 180 * age * age));
  }
  static const int kWay[kBests][2] = {
      {-kRightTurnGoes, 0}, {kRightTurnGoes, 0}, {0, -kSpeedingUpGoes}, {0, kSpeedingUpGoes}};
  for (unsigned i = 0; i < kBests; ++i) {
    if (v.mark[i] <= 0) continue;
    const double mx = x + kWay[i][0] * r * v.mark[i] / 1000,
                 my = y + kWay[i][1] * r * v.mark[i] / 1000;
    pen.disc(mx, my, 8 * u, kCyan);
    pen.disc(mx, my, 5 * u, kDial);
  }
  if (!v.has_dot) return;
  const double dx = x + r * v.dot.x / 1000, dy = y + r * v.dot.y / 1000;
  pen.line(x, y, dx, dy, 3 * u, kWhite);
  pen.disc(dx, dy, 21 * u, dial.accent, 80);
  pen.disc(dx, dy, 13 * u, kWhite);
  pen.disc(dx, dy, 10 * u, dial.accent);
}

struct Gauge {
  int16_t fill;
  uint32_t color;
};
/* Three rows of small squares around the number, lit up to it. */
void paint_gauge(lv_event_t* e) {
  static const int kSteps = 40;
  const Gauge& g = *static_cast<const Gauge*>(lv_event_get_user_data(e));
  const lv_area_t a = area_of(lv_event_get_current_target_obj(e));
  const double u = (a.x2 - a.x1 + 1) / 190.0;
  const double x = (a.x1 + a.x2) / 2.0, y = (a.y1 + a.y2) / 2.0;
  const int half = std::max(static_cast<int>(2.5 * u + 0.5), 1);
  Pen pen(e);
  for (int i = 0; i <= kSteps; ++i) {
    const double angle = (140 + 260.0 * i / kSteps) * M_PI / 180;
    const bool lit = g.fill > 0 && i * 1000 <= g.fill * kSteps;
    for (int row = 0; row < 3; ++row) {
      const double radius = (88 - 9 * row) * u;
      const int px = static_cast<int>(x + radius * cos(angle) + 0.5),
                py = static_cast<int>(y + radius * sin(angle) + 0.5);
      const lv_area_t s = {px - half, py - half, px + half - 1, py + half - 1};
      pen.fill(s, 0, lit ? g.color : kStroke);
    }
  }
}

/* `s` with its lines broken at spaces only. The kit's LVGL also breaks after
 * "." or "-", which splits "1.2 g" over two lines. */
void at_spaces(const char* s, const lv_font_t* font, int32_t width, char* out, size_t room) {
  snprintf(out, room, "%s", s);
  char* line = out;
  char* space = NULL;  // the last one in the line
  for (char* p = out;; ++p) {
    const char end = *p;
    if (end && end != ' ') continue;
    *p = 0;
    const bool over = draw::text_width(line, font) > width;
    *p = end;
    if (over && space) {
      *space = '\n';
      line = space + 1;
    }
    if (!end) return;
    space = p;
  }
}

class Canvas {
 public:
  bool ok;
  const Fit fit;
  const Fonts fonts;

  Canvas(lv_obj_t* screen, int width, int height, const Fonts& given,
         void (*cut)(const char*, int32_t, int32_t))
      : ok(true), fit(width, height), fonts(fonts_for(fit, given)), screen_(screen), cut_(cut) {
    ok = draw::box(screen, 0, 0, width, height, kBg, LV_OPA_COVER, 0) != NULL;
  }

  void box(int x, int y, int w, int h, uint32_t color, int radius) {
    const int ww = fit.px(x + w) - fit.px(x), hh = fit.py(y + h) - fit.py(y);
    if (ww < 1 || hh < 1) return;
    ok = draw::box(screen_, fit.ox + fit.px(x), fit.oy + fit.py(y), ww, hh, color, LV_OPA_COVER,
                   fit.px(radius)) &&
         ok;
  }
  void outlined(const Box& b, uint32_t fill, uint32_t stroke, int edge) {
    box(b.x, b.y, b.w, b.h, stroke, edge > 2 ? 3 : 5);
    box(b.x + edge, b.y + edge, b.w - 2 * edge, b.h - 2 * edge, fill, edge > 2 ? 3 : 4);
  }
  /* One line centred on `y`; the x and width in pixels of the scaled layout. */
  void text_px(int x, int y, int width, const char* text, uint32_t color, const lv_font_t* font,
               lv_text_align_t align) {
    if (!text[0]) return;
    if (cut_) {
      const int32_t needs = draw::text_width(text, font);
      if (needs > width) cut_(text, needs, width);
    }
    lv_obj_t* label = draw::label(screen_, text, font, color, fit.ox + x,
                                  fit.oy + fit.py(y) - lv_font_get_line_height(font) / 2, width);
    if (label)
      lv_obj_set_style_text_align(label, align, 0);
    else
      ok = false;
  }
  void text(int x, int y, int w, const char* s, uint32_t color, const lv_font_t* font,
            lv_text_align_t align) {
    text_px(fit.px(x), y, fit.px(w), s, color, font, align);
  }
  /* A decimal point on the line of digits of `font` centred on `y`. */
  void dot_px(int x, int y, const lv_font_t* font, int side) {
    const int top = fit.oy + fit.py(y) - lv_font_get_line_height(font) / 2;
    const int base = top + lv_font_get_line_height(font) - font->base_line;
    ok = draw::box(screen_, fit.ox + x, base - side, side, side, kWhite, LV_OPA_COVER, side / 2) &&
         ok;
  }
  int width(const char* s, const lv_font_t* font) const { return draw::text_width(s, font); }
  int lines(const char* s, int w) const {
    lv_point_t size;
    lv_text_get_size(&size, s, fonts.line, 0, 0, fit.px(w), LV_TEXT_FLAG_NONE);
    return static_cast<int>(size.y / lv_font_get_line_height(fonts.line));
  }
  void paragraph(int x, int y, int w, const char* s, uint32_t color, int lines) {
    char text[sizeof(View().note)];
    at_spaces(s, fonts.line, fit.px(w), text, sizeof(text));
    if (cut_) {
      const int needs = this->lines(text, w);
      if (needs > lines) cut_(s, needs, lines);
    }
    lv_obj_t* label = draw::paragraph(screen_, text, fonts.line, color, fit.ox + fit.px(x),
                                      fit.oy + fit.py(y), fit.px(w), lines);
    if (!label) ok = false;
    if (label && cut_) split(label, text);
  }
  /* For the tests: a word or a number over two lines. */
  void split(lv_obj_t* label, const char* text) const {
    lv_obj_update_layout(label);
    lv_point_t before = {0, 0}, at = {0, 0};
    for (uint32_t i = 1; text[i]; ++i) {
      if (strchr(" \n", text[i - 1]) || strchr(" \n", text[i])) continue;
      lv_label_get_letter_pos(label, i - 1, &before);
      lv_label_get_letter_pos(label, i, &at);
      if (at.y != before.y) cut_(text, static_cast<int32_t>(i), -1);
    }
  }
  void logo() { art(kLogo, paint_logo, NULL, 0); }
  /* `what` stays valid until the frame is drawn. */
  void art(const Box& b, lv_event_cb_t paint, const void* what, uint32_t color) {
    const int w = fit.px(b.x + b.w) - fit.px(b.x), h = fit.px(b.y + b.h) - fit.px(b.y);
    if (w < 1 || h < 1) return;
    const int y = fit.py(b.y + b.h * 0.5) - h / 2;
    lv_obj_t* obj = draw::box(screen_, fit.ox + fit.px(b.x), fit.oy + y, w, h, 0, LV_OPA_TRANSP, 0);
    if (!obj) {
      ok = false;
      return;
    }
    lv_obj_set_clickable(obj, false);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    ok = lv_obj_add_event_cb(obj, paint, LV_EVENT_DRAW_MAIN, const_cast<void*>(what)) != NULL && ok;
  }
  /* `used` thousandths of it filled. */
  void bar(int x, int y, int w, int h, int used, uint32_t color) {
    box(x, y, w, h, kStroke, h / 2);
    if (used > 0) box(x, y, std::max(w * used / 1000, h), h, color, h / 2);
  }
  /* The larger font where the text fits it. */
  const lv_font_t* fitting(const char* s, int w, const lv_font_t* large, const lv_font_t* small) {
    return width(s, large) <= fit.px(w) ? large : small;
  }
  void button(const Box& b, const char* label, bool focus, bool idle, uint32_t stroke) {
    outlined(b, kField, stroke, 2);
    if (focus) {
      box(b.x + 4, b.y + 4, b.w - 8, b.h - 8, kCyan, 4);
      box(b.x + 7, b.y + 7, b.w - 14, b.h - 14, kField, 3);
    }
    text(b.x, b.y + 24, b.w, label, idle ? kIdle : kWhite, fonts.item, kCenter);
  }

 private:
  Canvas(const Canvas&);
  Canvas& operator=(const Canvas&);
  lv_obj_t* screen_;
  void (*cut_)(const char*, int32_t, int32_t);
};

uint32_t tone_color(uint8_t tone, uint32_t accent, uint32_t plain) {
  switch (tone) {
    case kMuted:
      return kGrey;
    case kAccent:
      return accent;
    case kGood:
      return kGreen;
    case kWarn:
      return kAmber;
    case kBad:
      return kRed;
    default:
      return plain;
  }
}

/* The big number: the kit's largest font has digits only. */
void big_number(Canvas& c, int x, int y, const char* s, const char* unit) {
  const Fonts& f = c.fonts;
  int at = c.fit.px(x);
  if (s[0] == '-') {
    c.text_px(at, y, c.fit.px(60), s, kGrey, f.title, kLeft);
    return;
  }
  for (; *s; ++s) {
    if (*s == '.') {
      const int side = std::max(c.fit.px(13), 2);
      c.dot_px(at + side / 3, y, f.code, side);
      at += side + side * 2 / 3;
      continue;
    }
    const char digit[2] = {*s, 0};
    const int w = c.width(digit, f.code);
    c.text_px(at, y, w, digit, kWhite, f.code, kLeft);
    at += w;
  }
  c.text_px(at + c.fit.px(12), y + 18, c.fit.px(40), unit, kGrey, f.item, kLeft);
}

void draw_live(Canvas& c, const View& v, uint32_t accent, Dial* dial) {
  const Fonts& f = c.fonts;
  const ViewLive& l = v.live;
  const Box now = {36, 60, 330, 300}, plot = {378, 60, 500, 300}, best = {890, 60, 354, 300};
  c.outlined(now, kPanel, kStroke, 2);
  c.text(60, 85, 290, "RIGHT NOW", kGrey, f.line, kLeft);
  big_number(c, 58, 162, l.total, "g");
  c.text(60, 244, 296, l.word, accent, f.item, kLeft);
  c.text(60, 284, 296, l.more, kGrey, f.line, kLeft);
  c.text(60, 328, 296, l.speed, kWhite, f.item, kLeft);

  c.outlined(plot, kPanel, kStroke, 2);
  dial->live = &l;
  dial->accent = accent;
  c.art(kDialBox, paint_dial, dial, 0);
  if (l.labels) {  // what the driver does to send the dot there
    c.text(568, 83, 120, kSpeedingUpGoes > 0 ? "BRAKE" : "GAS", kGrey, f.line, kCenter);
    c.text(568, 339, 120, kSpeedingUpGoes > 0 ? "GAS" : "BRAKE", kGrey, f.line, kCenter);
    c.text(394, 195, 100, kRightTurnGoes < 0 ? "RIGHT" : "LEFT", kGrey, f.line, kLeft);
    c.text(394, 225, 100, "TURN", kGrey, f.line, kLeft);
    c.text(764, 195, 100, kRightTurnGoes < 0 ? "LEFT" : "RIGHT", kGrey, f.line, kRight);
    c.text(764, 225, 100, "TURN", kGrey, f.line, kRight);
  }
  c.text(764, 335, 100, l.ring, kGrey, f.line, kRight);

  c.outlined(best, kPanel, kStroke, 2);
  c.text(910, 85, 314, "SESSION BEST", kGrey, f.line, kLeft);
  static const char* const kNames[kBests] = {"Left turn", "Right turn", "Braking", "Launch"};
  for (unsigned i = 0; i < kBests; ++i) {
    const int y = 130 + 60 * static_cast<int>(i);
    c.text(910, y, 170, kNames[i], kWhite, f.line, kLeft);
    c.text(1084, y, 140, l.best[i], kWhite, f.line, kRight);
    c.bar(910, y + 20, 314, 6, l.fill[i], i < kBraking ? kCyan : accent);
  }
}

void draw_best(Canvas& c, const View& v, uint32_t accent, Gauge* gauges) {
  const Fonts& f = c.fonts;
  for (int i = 0; i < 3; ++i) {
    const ViewGauge& g = v.gauges[i];
    const Box b = {36 + 408 * i, 60, 392, 300};
    c.outlined(b, kPanel, kStroke, 2);
    c.text(b.x + 10, 83, b.w - 20, g.title, kGrey, f.line, kCenter);
    gauges[i].fill = g.fill;
    gauges[i].color = g.warm ? accent : kCyan;
    const Box arc = {b.x + 101, 105, 190, 190};
    c.art(arc, paint_gauge, &gauges[i], 0);
    c.text(b.x + 126, 194, 140, g.value, kWhite, f.title, kCenter);
    if (g.fill > 0) c.text(b.x + 126, 232, 140, "g", kGrey, f.line, kCenter);
    c.text(b.x + 10, 291, b.w - 20, g.line[0], kWhite, f.item, kCenter);
    c.text(b.x + 10, 333, b.w - 20, g.line[1], kGrey, f.line, kCenter);
  }
}

void draw_lines(Canvas& c, int x, int y, int w, int step, const ViewLine* lines, unsigned count,
                uint32_t accent) {
  const lv_font_t* font = c.fonts.line;
  for (unsigned i = 0; i < count; ++i, y += step) {
    const int from = c.fit.px(x), label = c.width(lines[i].label, font), gap = c.fit.px(12);
    c.text_px(from, y, label, lines[i].label, kGrey, font, kLeft);
    c.text_px(from + label + gap, y, c.fit.px(x + w) - from - label - gap, lines[i].value,
              tone_color(lines[i].tone, accent, kWhite), font, kRight);
  }
}

void draw_check(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  const Box sent = {36, 60, 560, 300}, checks = {608, 60, 636, 300};
  c.outlined(sent, kPanel, kStroke, 2);
  c.text(60, 85, 512, "READINGS FROM THE CAR", kGrey, f.line, kLeft);
  draw_lines(c, 60, 128, 512, 41, v.lines, kCheckRows, accent);
  c.outlined(checks, kPanel, kStroke, 2);
  c.text(632, 85, 588, "SENSOR CHECK", kGrey, f.line, kLeft);
  draw_lines(c, 632, 128, 588, 41, v.checks, 3, accent);
  c.box(632, 238, 588, 2, kStroke, 0);
  c.paragraph(632, 248, 588, v.note, kWhite, 3);
}

void draw_history(Canvas& c, const View& v) {
  const Fonts& f = c.fonts;
  const Box list = {36, 60, 1208, 300};
  c.outlined(list, kPanel, kStroke, 2);
  static const int kAt[5] = {60, 420, 640, 840, 1040}, kWide[5] = {350, 200, 180, 180, 180};
  static const char* const kHeads[5] = {"SESSION", "CORNER", "BRAKING", "LAUNCH", "TIME"};
  for (unsigned i = 0; i < 5; ++i) c.text(kAt[i], 85, kWide[i], kHeads[i], kGrey, f.line, kLeft);
  if (!v.row_count) c.text(60, 210, 1160, "No sessions yet", kWhite, f.item, kCenter);
  for (unsigned i = 0; i < v.row_count; ++i) {
    const ViewSession& s = v.rows[i];
    const int y = 135 + 47 * static_cast<int>(i);
    c.text(kAt[0], y, kWide[0], s.when, kWhite, f.line, kLeft);
    c.text(kAt[1], y, kWide[1], s.corner, s.checked[0] ? kWhite : kAmber, f.line, kLeft);
    c.text(kAt[2], y, kWide[2], s.braking, s.checked[1] ? kWhite : kAmber, f.line, kLeft);
    c.text(kAt[3], y, kWide[3], s.launch, s.checked[2] ? kWhite : kAmber, f.line, kLeft);
    c.text(kAt[4], y, kWide[4], s.minutes, kGrey, f.line, kLeft);
  }
}

void draw_settings(Canvas& c, const View& v, uint32_t accent) {
  const Fonts& f = c.fonts;
  const Box list = {36, 60, 768, 362}, card = {816, 60, 428, 362};
  c.outlined(list, kPanel, kStroke, 2);
  for (unsigned i = 0; i < kSettingRows; ++i) {
    const Box b = setting_box(i);
    if (v.focus == static_cast<int>(i)) c.outlined(b, kField, kCyan, 3);
    c.text(64, b.y + 21, 340, v.lines[i].label, kWhite, f.item, kLeft);
    c.text(410, b.y + 21, 366, v.lines[i].value, tone_color(v.lines[i].tone, accent, kWhite),
           f.item, kRight);
  }
  c.outlined(card, kPanel, kStroke, 2);
  c.box(card.x + 2, card.y + 2, card.w - 4, 4, accent, 0);
  c.text(836, 94, 388, v.note_title, kWhite, f.item, kLeft);
  c.paragraph(836, 126, 388, v.note, kGrey, 7);
}

}  // namespace

uint32_t Painter::accent(unsigned index) {
  static const uint32_t kColors[kAccents] = {0xff5500, 0x00a3ff, 0x39ff14,
                                             0xa033ff, 0xff1435, 0xf2ff00};
  return kColors[index < kAccents ? index : 0];
}

Painter::Painter() : cut(NULL), view_(NULL) {
  custom_.draw = &Painter::draw;
  custom_.hit = NULL;
  custom_.context = this;
  custom_.key = 0;
}

nbt::ui::Page& Painter::page(const View& view) {
  view_ = &view;
  uint32_t key = 2166136261u;
  const unsigned char* p = reinterpret_cast<const unsigned char*>(&view);
  for (size_t i = 0; i < sizeof(view); ++i) key = (key ^ p[i]) * 16777619u;
  custom_.key = key;
  page_.custom = &custom_;
  page_.backdrop = nbt::ui::kBackdropDim;
  return page_;
}

int Painter::draw(void* self, const nbt::ui::DrawContext& where) {
  // What the drawing calls look at when LVGL gets to them.
  static Dial dial;
  static Gauge gauges[3];
  const Painter& p = *static_cast<const Painter*>(self);
  lv_display_t* display = lv_obj_get_display(where.screen);
  if (!display || !p.view_) return -1;
  const int width = lv_display_get_horizontal_resolution(display),
            height = lv_display_get_vertical_resolution(display);
  if (width <= 0 || height <= 0) return -1;
  const View& v = *p.view_;
  const uint32_t color = accent(v.accent);
  Canvas c(where.screen, width, height, where.fonts, p.cut);
  const Fonts& f = c.fonts;
  c.logo();
  c.text(82, 27, 278, "Grip Map", kWhite, f.item, kLeft);
  c.text(370, 27, 874, v.status, tone_color(v.status_tone, color, kWhite), f.line, kRight);
  c.box(36, 51, 128, 2, color, 0);
  c.box(164, 51, 1080, 2, kStroke, 0);
  switch (v.page) {
    case kLivePage:
      draw_live(c, v, color, &dial);
      break;
    case kBestPage:
      draw_best(c, v, color, gauges);
      break;
    case kCheckPage:
      draw_check(c, v, color);
      break;
    case kHistoryPage:
      draw_history(c, v);
      break;
    default:
      draw_settings(c, v, color);
      break;
  }
  for (unsigned i = 0; i < v.button_count; ++i)
    c.button(button_box(i, v.button_count), v.buttons[i], v.focus == static_cast<int>(i),
             v.idle[i] != 0, v.chosen == static_cast<int>(i) ? color : kStroke);
  c.box(0, 433, 1280, 2, kStroke, 0);
  c.text(36, 457, 780, v.footer, kGrey, f.line, kLeft);
  c.text(830, 457, 414, v.keys, kGrey, f.line, kRight);
  return c.ok ? 0 : -1;
}

int Painter::hit(const View& v, int width, int height, int px, int py) {
  if (width <= 0 || height <= 0) return -1;
  const Fit fit(width, height);
  const double x = (px - fit.ox) / fit.x, y = (py - fit.oy) / fit.y;
  if (v.page == kSettingsPage) {
    for (unsigned i = 0; i < kSettingRows; ++i)
      if (setting_box(i).has(x, y)) return static_cast<int>(i);
  }
  for (unsigned i = 0; i < v.button_count; ++i)
    if (button_box(i, v.button_count).has(x, y)) return static_cast<int>(i);
  return -1;
}

}  // namespace grip
