// SPDX-License-Identifier: MPL-2.0
/* Grip Map as NBT Manager starts it: the bridge, the window, the first frame,
 * READY, then the loop. A health check draws an empty circle off screen and
 * touches neither the data folder nor car data. */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app/cluster.hpp"
#include "app/lost_link.hpp"
#include "app/phone.hpp"
#include "app/repaint.hpp"
#include "core/stamp.hpp"
#include "core/standstill.hpp"
#include "nbt/app/car_data.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/lifecycle.hpp"
#include "nbt/app/log.hpp"
#include "nbt/ui/window.hpp"
#include "store/disk.hpp"
#include "ui/paint.hpp"
#include "ui/screens.hpp"

namespace {

using grip::Screens;
using nbt::app::log_debug;
using nbt::app::log_info;
using nbt::app::monotonic_ms;

const uint64_t kFrameMs = 100;     // the circle moves ten times a second at most
const uint64_t kGapMs = 3000;      // a loop that stood still this long was set aside
const uint64_t kReportMs = 10000;  // the debug log's line about the feed
// People push an app's entry in iDrive twice: the second push reaches Grip Map
// as it comes up, and would press what the knob is on.
const uint64_t kQuietMs = 500;

void rest(unsigned ms) {
  const timespec delay = {0, static_cast<long>(ms) * 1000000L};
  nanosleep(&delay, NULL);  // cut short by a signal: only sooner
}

void apply_settings(const nbt::app::Lifecycle& lifecycle) {
  nbt::app::log_set_debug(!strcmp(lifecycle.settings().get("debug_log", "off"), "on"));
}

bool presses(nbt::ui::NavKey key) {
  return key == nbt::ui::kNavSelect || key == nbt::ui::kNavTap || key == nbt::ui::kNavHold;
}

/* False for a move Grip Map has no use for. */
bool to_key(nbt::ui::NavKey from, grip::Key* to) {
  switch (from) {
    case nbt::ui::kNavPrev:
    case nbt::ui::kNavUp:
    case nbt::ui::kNavPageUp:
      *to = grip::kTurnLeft;
      return true;
    case nbt::ui::kNavNext:
    case nbt::ui::kNavDown:
    case nbt::ui::kNavPageDown:
      *to = grip::kTurnRight;
      return true;
    case nbt::ui::kNavLeft:
      *to = grip::kTiltLeft;
      return true;
    case nbt::ui::kNavRight:
      *to = grip::kTiltRight;
      return true;
    case nbt::ui::kNavSelect:
      *to = grip::kPress;
      return true;
    case nbt::ui::kNavBack:
      *to = grip::kBackKey;
      return true;
    case nbt::ui::kNavOption:
      *to = grip::kOptionKey;
      return true;
    default:
      return false;
  }
}

class App {
 public:
  App(nbt::app::Lifecycle& lifecycle, nbt::ui::Window& window, grip::Disk& disk)
      : lifecycle_(lifecycle),
        window_(window),
        lost_(window),
        screens_(disk),
        granted_(false),
        phone_failed_(false),
        due_(true),
        gave_up_(false),
        drawn_at_(0),
        slowest_(0),
        told_(grip::kMotionUnknown),
        refused_(grip::RefusedFrames::kTries) {}

  void start(bool load) {
    const uint64_t now = monotonic_ms();
    const grip::Loaded loaded = screens_.start(load, now);
    if (load) {
      static const char* const kNames[] = {"loaded", "first run", "damaged, starting afresh",
                                           "from a newer version, left alone",
                                           "unreadable, left alone"};
      log_info("memory: %s", kNames[loaded]);
      granted_ = car_.init();
      log_info("car data %s", granted_ ? "available" : "not granted");
      log_info("phone page %s", phone_.start() ? "on" : "off");
      log_info("cluster and head-up display %s", cluster_.start() ? "granted" : "not granted");
    }
    screens_.tick(now, grip::kMotionUnknown, granted_ || !load);
    screens_.refresh();
  }
  bool draw(uint64_t now) {
    if (!grip::repaint(window_, painter_.page(screens_.view()), now)) return false;
    const uint64_t took = monotonic_ms() - now;
    if (took > slowest_) slowest_ = took;
    drawn_at_ = now;
    due_ = false;
    return true;
  }
  int run();

 private:
  void look(uint64_t now);
  void show(uint64_t now);
  void tell_phone(uint64_t now);
  void report(uint64_t now);
  void save();

  nbt::app::Lifecycle& lifecycle_;
  nbt::ui::Window& window_;
  grip::LostLink lost_;
  Screens screens_;
  grip::Painter painter_;
  nbt::app::CarData car_;
  grip::Standstill still_;
  grip::CarClock clock_;
  grip::Phone phone_;
  grip::Cluster cluster_;
  bool granted_, phone_failed_, due_, gave_up_;
  uint64_t drawn_at_, slowest_;
  grip::Motion told_;
  grip::RefusedFrames refused_;
};

void App::look(uint64_t now) {
  if (!granted_) return;
  char value[201];
  uint64_t sequence = 0;
  grip::Meter& meter = screens_.meter();
  if (car_.read("driving.acceleration", value, sizeof(value), &sequence))
    meter.accel(value, sequence, now);
  if (car_.read("driving.speedActual", value, sizeof(value), &sequence)) {
    still_.sample(value, sequence, now);
    meter.speed(value, sequence, now);
  }
  if (car_.read("navigation.GPSExtendedInfo", value, sizeof(value), &sequence))
    meter.heading(value, sequence, now);
  if (car_.read("vehicle.time", value, sizeof(value), &sequence))
    clock_.sample(value, sequence, now);
}

/* What is due goes on the screen, unless the display is refusing frames and it
 * is not yet time to ask it again. */
void App::show(uint64_t now) {
  if (refused_.waiting() ? !refused_.due(now) : !due_) return;
  if (draw(now)) {
    refused_.shown();
  } else if (!refused_.wait(now)) {
    log_info("the display refuses every frame: closing");
    lifecycle_.request_stop();
    gave_up_ = true;
  }
}

void App::tell_phone(uint64_t now) {
  const bool failed = !phone_.update(screens_, now);
  if (failed && !phone_failed_) log_info("the phone page could not be written");
  phone_failed_ = failed;
}

/* For a test in the car, with the package's debug log switched on. People attach
 * logs to public issues: of the GPS record only the heading is written. */
void App::report(uint64_t now) {
  char accel[201], heading[24] = "none";
  if (!granted_ || !car_.read("driving.acceleration", accel, sizeof(accel), NULL)) accel[0] = 0;
  const grip::Meter& m = screens_.meter();
  if (granted_ && m.feed().has_heading)
    snprintf(heading, sizeof(heading), "%.0f", m.feed().heading);
  log_debug("feed: %s heading %s, %u in 10 s, gap %u ms, checks %u and %u, slowest frame %u ms",
            accel, heading, static_cast<unsigned>(m.feed().per_ten_seconds),
            static_cast<unsigned>(m.feed().longest_gap_ms), m.checker().speed_changes(),
            m.checker().turns(), static_cast<unsigned>(slowest_));
  slowest_ = 0;
  (void)now;
}

/* The disk can take its time: the heartbeat goes on meanwhile. */
void App::save() {
  const nbt::app::Lifecycle::Beat beat(lifecycle_);
  const uint64_t from = monotonic_ms();
  screens_.save();
  log_debug("saved in %u ms", static_cast<unsigned>(monotonic_ms() - from));
}

int App::run() {
  grip::InputWait idle;
  uint64_t passed = monotonic_ms(), reported = passed, quiet_until = passed + kQuietMs;
  while (!lifecycle_.stopping()) {
    const uint64_t now = monotonic_ms();
    bool changed = false;
    lifecycle_.tick(now, "Grip Map", &changed);
    if (lifecycle_.stopping()) break;
    if (changed) apply_settings(lifecycle_);
    // Back from behind iDrive: what was read before does not count.
    const bool back = lifecycle_.consume_show_requested() || now - passed > kGapMs;
    if (back) {
      still_.forget();
      clock_.forget();
      screens_.meter().interrupt();
      due_ = true;
    }
    passed = now;

    window_.poll(now);
    if (back) {  // nor what was pressed while it stood aside
      window_.nav().drop();
      quiet_until = now + kQuietMs;
    }
    look(now);
    const grip::Motion motion = still_.motion(now);
    if (motion != told_) log_debug("motion: %d", static_cast<int>(motion));
    told_ = motion;
    screens_.tick(now, motion, granted_, clock_.now(now));
    bool input_came = false;
    for (nbt::ui::NavEvent event; window_.next(now, &event);) {
      input_came = true;
      grip::Key key;
      if (event.key == nbt::ui::kNavQuit) {
        log_info("BACK held: closing");
        lifecycle_.request_stop();
        break;
      }
      if (presses(event.key) && now < quiet_until) continue;
      // A press means what is on the screen. Something newer is shown first, and
      // while the display takes no frame only BACK works.
      if (presses(event.key)) {
        due_ = screens_.refresh() || due_;
        if (!refused_.waiting()) show(now);
      }
      if (refused_.waiting() && event.key != nbt::ui::kNavBack) continue;
      if (event.key == nbt::ui::kNavTap || event.key == nbt::ui::kNavHold) {
        const int slot = grip::Painter::hit(screens_.view(), window_.width(), window_.height(),
                                            event.x, event.y);
        if (slot >= 0) screens_.tap(static_cast<unsigned>(slot));
      } else if (to_key(event.key, &key)) {
        screens_.key(key);
      }
      if (screens_.closing()) {
        log_info("BACK: closing");
        lifecycle_.request_stop();
        break;
      }
    }
    if (lifecycle_.stopping()) break;

    // What the knob did shows at once, what the car does ten times a second.
    if (input_came || now - drawn_at_ >= kFrameMs) due_ = screens_.refresh() || due_;
    show(now);
    if (lifecycle_.stopping()) break;
    tell_phone(now);
    cluster_.update(screens_, now);
    if (screens_.wants_save(false)) {
      save();
      passed = monotonic_ms();
    }
    if (now - reported >= kReportMs) {
      report(now);
      reported = now;
    }
    if (idle.nap(input_came)) {
      rest(grip::InputWait::kNapMs);
    } else {
      const uint64_t start = monotonic_ms();
      window_.wait(grip::InputWait::kWaitMs);
      idle.waited(start, monotonic_ms());
    }
  }
  cluster_.stop();
  if (screens_.wants_save(true)) save();
  return gave_up_ ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  nbt::app::log_init("gripmap");
  nbt::app::Lifecycle lifecycle;
  const int started = lifecycle.init(argc, argv);
  if (started != 0) return started;
  nbt::app::log_install_crash_handlers();
  apply_settings(lifecycle);
  const bool check = lifecycle.is_check_mode();

  nbt::ui::Window window;
  const nbt::ui::WindowConfig look = {"Grip Map", 0, 0, false, NULL, 0};
  if (!window.open(lifecycle, look)) {
    log_info("no window");
    return 1;
  }
  grip::DataDir disk;
  if (!check && !disk.open(lifecycle.data_dir())) log_info("no data folder: nothing is kept");
  App* app = new App(lifecycle, window, disk);  // large: not on the stack
  int result = 1;
  app->start(!check);
  bool ok = true;
  grip::RefusedFrames first(grip::RefusedFrames::kStartTries);
  while (ok && !app->draw(monotonic_ms())) {
    ok = !check && first.wait(monotonic_ms()) && !lifecycle.stopping();
    if (ok)
      rest(grip::RefusedFrames::kGapMs);
    else
      log_info("the first frame could not be shown");
  }
  if (ok && lifecycle.send_ready()) {
    log_info("ready, %dx%d, caps %s", window.width(), window.height(), lifecycle.bridge_caps());
    if (check) {
      while (!lifecycle.stopping()) {
        lifecycle.tick(monotonic_ms(), "Grip Map", NULL);
        rest(250);
      }
      result = 0;
    } else {
      result = app->run();
    }
  }
  delete app;
  window.close();
  lifecycle.close_fds();
  return result;
}
