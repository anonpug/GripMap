// SPDX-License-Identifier: MPL-2.0
/* A made-up car that sends what a real one might: any unit, any direction, any
 * rate, a speed in whole km/h once a second that lags, noise and a GPS. */
#ifndef GRIP_TESTS_DRIVE_HPP
#define GRIP_TESTS_DRIVE_HPP

#include <math.h>
#include <stdio.h>

#include "core/meter.hpp"

struct Drive {
  double scale, forward_sign, side_sign;  // side_sign +1: right is positive
  unsigned every;                         // ms between two readings
  double noise;
  unsigned speed_lag;
  bool sends_forward, has_gps;
  uint64_t now, sequence;
  double v, heading;  // m/s, degrees
  double late[40];
  unsigned random;
  char text[96], speed_text[64], gps_text[128];

  Drive()
      : scale(1),
        forward_sign(1),
        side_sign(-1),
        every(100),
        noise(0.05),
        speed_lag(400),
        sends_forward(true),
        has_gps(true),
        now(1000),
        sequence(0),
        v(0),
        heading(350),
        random(7) {
    for (int i = 0; i < 40; ++i) late[i] = 0;
    text[0] = speed_text[0] = gps_text[0] = 0;
  }
  double rough() {
    random = random * 1103515245u + 12345u;
    return ((random >> 16 & 1023) / 511.5 - 1) * noise;
  }
  /* `forward` and `side` (right positive) in g, for `seconds`. */
  void go(grip::Meter& m, double forward, double side, double seconds) {
    for (uint64_t end = now + static_cast<uint64_t>(seconds * 1000); now < end; now += 50) {
      const double a = v <= 0 && forward < 0 ? 0 : forward, r = v > 1 ? side : 0;
      v = fmax(v + a * grip::kGravity * 0.05, 0);
      if (v > 1) heading += r * grip::kGravity / v * 0.05 * 180 / M_PI;
      heading = fmod(heading + 360, 360);
      for (int i = 39; i > 0; --i) late[i] = late[i - 1];
      late[0] = v;
      if (now % every < 50) {
        const double unit = grip::kGravity * scale;
        char lon[24];
        snprintf(lon, sizeof(lon), "%.2f",
                 sends_forward ? forward_sign * a * unit + rough() * scale : 65535.0);
        snprintf(text, sizeof(text), "{\"acceleration\":{\"lateral\":%1.2f,\"longitudinal\":%s}}",
                 side_sign * r * unit + rough() * scale, lon);
        m.accel(text, ++sequence, now);
      }
      if (now % 1000 < 50) {
        snprintf(speed_text, sizeof(speed_text), "{\"speedActual\":%d}",
                 static_cast<int>(late[speed_lag / 50] * 3.6));
        m.speed(speed_text, ++sequence, now);
        if (has_gps) {
          snprintf(gps_text, sizeof(gps_text),
                   "{\"GPSExtendedInfo\":{\"altitude\":200,\"heading\":%.4f,\"quality\":3,"
                   "\"speed\":%d}}",
                   heading, static_cast<int>(v * 3.6));
          m.heading(gps_text, ++sequence, now);
        }
      }
      m.tick(now);
    }
  }
  /* Around the block: starts, stops, two lefts and two rights. */
  void block(grip::Meter& m) {
    for (int i = 0; i < 2; ++i) {
      go(m, 0, 0, 3);
      go(m, 0.25, 0, 6);
      go(m, 0, i ? 0.3 : -0.3, 9);
      go(m, 0.02, 0, 4);
      go(m, 0, i ? -0.35 : 0.35, 9);
      go(m, -0.4, 0, 5);
      go(m, 0, 0, 2);
    }
  }
};

#endif
