// SPDX-License-Identifier: MPL-2.0
/* Draws every screen off screen, at the sizes the cars have, and fails when a
 * text does not fit its place. With a folder, writes them as PPM. A made-up
 * drive of a made-up car: not a photograph of one. */
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

#include "check.hpp"
#include "drive.hpp"
#include "fake_disk.hpp"
#include "nbt/ui/renderer.hpp"
#include "ui/paint.hpp"
#include "ui/screens.hpp"

static unsigned cuts = 0;
static const char* drawn = "";
static int drawn_width = 0;
static void cut(const char* text, int32_t width, int32_t room) {
  ++cuts;
  if (room < 0)
    printf("%s at %d: \"%s\" splits a word at %d\n", drawn, drawn_width, text,
           static_cast<int>(width));
  else
    printf("%s at %d: \"%s\" needs %d, has %d\n", drawn, drawn_width, text, static_cast<int>(width),
           static_cast<int>(room));
}

struct Shots {
  std::string dir;
  int width, height;
  std::vector<unsigned char> pixels;
  nbt::ui::Frame frame;
  nbt::ui::PageRenderer renderer;
  Painter painter;

  Shots(const char* to, int w, int h)
      : dir(to), width(w), height(h), pixels(static_cast<size_t>(w * h * 4)) {
    frame.pixels = &pixels[0];
    frame.width = static_cast<size_t>(w);
    frame.height = static_cast<size_t>(h);
    frame.stride = static_cast<size_t>(w) * 4;
    painter.cut = cut;
  }
  void take(Screens& s, const char* name) {
    drawn = name;
    drawn_width = width;
    s.refresh();
    renderer.invalidate();
    CHECK(renderer.render(painter.page(s.view()), frame, NULL));
    if (dir.empty()) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s-%dx%d.ppm", dir.c_str(), name, width, height);
    FILE* f = fopen(path, "wb");
    CHECK(f);
    fprintf(f, "P6\n%d %d\n255\n", width, height);
    std::vector<unsigned char> rgb(static_cast<size_t>(width * height * 3));
    for (size_t i = 0; i < rgb.size() / 3; ++i)
      rgb[i * 3] = pixels[i * 4 + 2], rgb[i * 3 + 1] = pixels[i * 4 + 1],
              rgb[i * 3 + 2] = pixels[i * 4];
    CHECK(fwrite(&rgb[0], 1, rgb.size(), f) == rgb.size() && fclose(f) == 0);
  }
};

/* From one force to another, as a driver gets there. */
static void ease(Drive& d, Meter& m, double* at, double forward, double side, double seconds) {
  const int steps = static_cast<int>(seconds * 20);
  const double from = at[0], from_side = at[1];
  for (int i = 1; i <= steps; ++i) {
    const double t = static_cast<double>(i) / steps, s = t * t * (3 - 2 * t);
    d.go(m, from + (forward - from) * s, from_side + (side - from_side) * s, 0.05);
  }
  at[0] = forward, at[1] = side;
}

static void lap(Drive& d, Meter& m, double* at) {
  static const double kLap[][3] = {
      {.42, .1, 1.6}, {.3, -.3, 1.4}, {-.1, -.6, 1.2}, {-.2, -.82, 1.6}, {.2, -.6, 1.2},
      {.4, 0, 1.6},   {-.94, .05, 1}, {-.6, .5, 1},    {-.1, .79, 1.6},  {.3, .5, 1.4},
      {.35, .1, 1.4}, {-.5, -.4, 1},  {.1, -.5, 1.2},  {-.3, .3, 1.2},   {-.2, .68, 1.2}};
  for (unsigned i = 0; i < sizeof(kLap) / sizeof(kLap[0]); ++i)
    ease(d, m, at, kLap[i][0], kLap[i][1], kLap[i][2]);
}

static void put(FakeDisk& disk, const Kept& kept) {
  char text[kMemoryRoom];
  const size_t size = write_memory(kept, text);
  disk.files["gripmap.dat"].assign(text, text + size);
}

static void all(const char* dir, int width, int height) {
  Shots s(dir, width, height);
  FakeDisk disk;
  Screens a(disk);
  Drive d;
  Kept past;
  static const double kPast[7][5] = {{.91, .64, .88, .41, 15}, {.52, .58, .62, .37, 15},
                                     {.83, .79, .97, .52, 15}, {.44, .39, .55, 0, 15},
                                     {.61, .72, .7, .45, 15},  {.31, .33, .42, .28, 0},
                                     {.36, .3, .4, .25, 0}};
  past.sessions = 7;
  for (unsigned i = 0; i < 7; ++i) {
    Entry& e = past.history[i];
    e.date = 20261222 - i * 3;
    e.time = static_cast<uint16_t>(1741 - i * 105);
    e.minutes = static_cast<uint16_t>(24 + i * 17 % 40);
    for (unsigned k = 0; k < kBests; ++k) e.g[k] = kPast[i][k];
    e.trusted = static_cast<uint8_t>(kPast[i][4]);
  }
  put(disk, past);
  a.start(true, d.now);
  a.tick(d.now, kMotionUnknown, true);
  s.take(a, "waiting");
  a.tick(d.now, kMotionUnknown, false);
  s.take(a, "no-permission");
  d.go(a.meter(), 0, 0, 3);
  a.tick(d.now, kStandingStill, true);
  a.key(kOptionKey);
  for (int i = 0; i < 6; ++i) a.key(kTurnRight);
  a.key(kPress);
  s.take(a, "check-first");
  a.key(kBackKey), a.key(kBackKey);
  for (int i = 0; i < 4; ++i) d.block(a.meter()), a.tick(d.now, kMoving, true);

  a.meter().reset_session(d.now);
  double at[2] = {0, 0};
  d.noise = 0.12;
  d.go(a.meter(), 0, 0, 3);
  ease(d, a.meter(), at, 0.48, 0, 0.6);
  d.go(a.meter(), 0.48, 0, 2.7);
  lap(d, a.meter(), at);
  a.tick(d.now, kMoving, true);
  s.take(a, "live-moving");
  for (int i = 0; i < 2; ++i) {
    a.key(kOptionKey);
    for (int k = 0; k < 3; ++k) a.key(kTurnRight);
    a.key(kPress), a.key(kBackKey);
    if (!i) s.take(a, "live-labels");
  }
  ease(d, a.meter(), at, -0.4, 0, 2);
  d.go(a.meter(), -0.4, 0, 9);
  d.go(a.meter(), 0, 0, 3);
  a.tick(d.now, kStandingStill, true);
  s.take(a, "live");
  a.key(kPress);
  s.take(a, "best");
  a.key(kTurnRight), a.key(kPress);
  a.key(kTurnRight), a.key(kPress);
  s.take(a, "best-clear");
  a.key(kBackKey), a.key(kTurnRight), a.key(kPress);
  s.take(a, "history");
  a.key(kPress);
  s.take(a, "history-older");
  a.key(kTurnRight), a.key(kPress);
  s.take(a, "history-clear");
  a.key(kBackKey), a.key(kTurnRight), a.key(kPress);
  s.take(a, "live-reset");
  a.key(kOptionKey);
  for (int i = 0; i < 6; ++i) a.key(kTurnRight);
  a.key(kPress);
  s.take(a, "check");
  a.key(kOptionKey);
  for (int i = 0; i < 6; ++i) a.key(kTurnLeft);
  for (unsigned i = 0; i < kSettingRows; ++i) {
    s.take(a, i == 0   ? "settings"
              : i == 3 ? "settings-labels"
              : i == 5 ? "settings-cluster"
                       : "settings-other");
    for (int k = 0; i + 2 < kSettingRows && k < 6; ++k) a.key(kPress), s.take(a, "settings-other");
    a.key(kTurnRight);
  }
  for (int i = 1; i < 6; ++i) {  // the accent colors on the dial
    a.key(kBackKey), a.key(kOptionKey), a.key(kPress), a.key(kBackKey);
    s.take(a, "accent");
  }

  // The widest numbers there can be, in km/h, for readings that do not match.
  FakeDisk other;
  Kept wide;
  wide.settings.metric = 1;
  wide.calibration.forward = wide.calibration.side = kNoMatch;
  for (unsigned i = 0; i < kBests; ++i) {
    wide.best[i].g = 1.99;
    wide.best[i].from_kmh = wide.best[i].to_kmh = 288;
    wide.best[i].ms = 88800;
  }
  Memory(other).load(&wide);
  wide.sessions = kHistory;
  for (unsigned i = 0; i < kHistory; ++i) {
    wide.history[i].date = 20281228;
    wide.history[i].time = 2048;
    wide.history[i].minutes = 48888;
    for (unsigned k = 0; k < kBests; ++k) wide.history[i].g[k] = 1.99;
  }
  put(other, wide);
  Screens w(other);
  CHECK(w.start(true, 0) == kLoaded);
  w.tick(0, kStandingStill, true);
  w.key(kOptionKey);
  s.take(w, "wrong-settings");
  for (int i = 0; i < 6; ++i) w.key(kTurnRight);
  w.key(kPress);
  s.take(w, "wrong-check");
  w.key(kBackKey), w.key(kBackKey);
  for (uint64_t i = 1; i < 4; ++i) {
    w.meter().accel("{\"acceleration\":{\"lateral\":-19.40,\"longitudinal\":-19.40}}", i, 100 * i);
    w.meter().speed("{\"speedActual\":288}", i, 100 * i);
    w.meter().heading("{\"GPSExtendedInfo\":{\"heading\":-288.0000}}", i, 100 * i);
  }
  w.tick(400, kStandingStill, true);
  s.take(w, "wide-live");
  w.key(kPress), w.key(kTurnRight), w.key(kPress);
  s.take(w, "wide-best");
  w.key(kBackKey), w.key(kTurnRight), w.key(kPress);
  s.take(w, "wide-history");
  w.key(kOptionKey);
  s.take(w, "wide-settings");
  for (int i = 0; i < 6; ++i) w.key(kTurnRight);
  w.key(kPress);
  s.take(w, "wide-check");

  // Gas and brake checked, left and right the owner's word: the check's note.
  FakeDisk fourth;
  Kept half;
  half.calibration.forward = kMatches;
  half.settings.side = 1;
  put(fourth, half);
  Screens o(fourth);
  CHECK(o.start(true, 0) == kLoaded);
  o.tick(0, kStandingStill, true);
  o.key(kOptionKey);
  for (int i = 0; i < 6; ++i) o.key(kTurnRight);
  o.key(kPress);
  s.take(o, "set-check");

  // Half a reading, and one that needs the speed.
  FakeDisk third;
  Screens h(third);
  h.start(true, 0);
  h.meter().accel("{\"acceleration\":{\"lateral\":65535.00,\"longitudinal\":3.00}}", 1, 100);
  h.tick(200, kStandingStill, true);
  s.take(h, "half");
  Drive e;
  e.sends_forward = false;
  e.go(h.meter(), 0, 0, 3);
  e.go(h.meter(), 0.4, 0, 5);
  h.tick(e.now, kMoving, true);
  s.take(h, "rough");
}

int main(int argc, char** argv) {
  static const int kSizes[][2] = {{1280, 480}, {1440, 540}, {800, 480}, {1024, 480}, {1920, 720}};
  const int only = argc > 2 ? atoi(argv[2]) : 0;
  for (int i = 0; i < 5; ++i)
    if (!only || kSizes[i][0] == only) all(argc > 1 ? argv[1] : "", kSizes[i][0], kSizes[i][1]);
  printf("gallery: %u checks passed, %u texts cut\n", checks_made, cuts);
  return cuts ? 1 : 0;
}
