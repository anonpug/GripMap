// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "check.hpp"
#include "fake_disk.hpp"
#include "store/memory.hpp"

/* A file's text with the sum at its end. */
static std::string sealed(const std::string& body) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < body.size(); ++i)
    h = (h ^ static_cast<unsigned char>(body[i])) * 16777619u;
  char end[20];
  snprintf(end, sizeof(end), "end %08lx\n", static_cast<unsigned long>(h));
  return body + end;
}

static Kept some(int n) {
  Kept k;
  k.settings.accent = static_cast<uint8_t>(n % 6);
  k.settings.metric = 1;
  k.settings.side = -1;
  k.settings.labels = static_cast<uint8_t>(n % 2);
  k.settings.cluster = static_cast<uint8_t>(n % kLooks);
  k.calibration.forward = kMatches;
  k.calibration.side = kNoMatch;
  k.calibration.in_g = true;
  k.calibration.forward_sign = -1;
  k.best[kBraking].g = 0.941 + n * 0.001;
  k.best[kBraking].from_kmh = 98.2;
  k.best[kBraking].to_kmh = 35;
  k.best[kBraking].ms = 2400;
  k.sessions = 2;
  k.history[0].date = 20261223;
  k.history[0].time = 1541;
  k.history[0].minutes = 42;
  k.history[0].trusted = 12;
  k.history[0].g[kLeftTurn] = 0.412;
  k.history[1].g[kLaunch] = 0.3 + n * 0.001;
  return k;
}
static std::string text(const Kept& k) {
  char out[kMemoryRoom];
  return std::string(out, write_memory(k, out));
}

int main() {
  const std::string one = text(some(1)), two = text(some(2));
  CHECK(one != two);
  Kept k;
  CHECK(read_memory(one.data(), one.size(), &k) == kLoaded && text(k) == one);
  // Cut short anywhere, or one byte changed: damaged, and nothing is taken.
  for (size_t i = 0; i < one.size(); ++i) {
    Kept same = some(2);
    CHECK(read_memory(one.data(), i, &same) == kDamaged);
    std::string bad = one;
    bad[i] = static_cast<char>(bad[i] ^ 1);
    CHECK(read_memory(bad.data(), bad.size(), &same) != kLoaded && text(same) == two);
  }

  {
    FakeDisk disk;
    Memory m(disk);
    Kept fresh;
    CHECK(m.load(&fresh) == kFirstRun && m.save(some(1)));
    Memory again(disk);
    CHECK(again.load(&fresh) == kLoaded && text(fresh) == one);
    disk.files["gripmap.dat"].resize(30);
    Memory damaged(disk);
    CHECK(damaged.load(&fresh) == kDamaged && disk.files.count("gripmap.bad"));
    CHECK(damaged.save(some(2)));
    const std::string newer = "gripmap 4\nwhatever\n";
    disk.files["gripmap.dat"].assign(newer.begin(), newer.end());
    Memory older(disk);
    CHECK(older.load(&fresh) == kNewer && !older.save(some(1)));
    CHECK(disk.files["gripmap.dat"].size() == newer.size());
    // A damaged file that cannot be set aside is not written over.
    disk.files["gripmap.dat"].resize(9);
    disk.step = disk.stop = 0;
    Memory stuck(disk);
    CHECK(stuck.load(&fresh) == kUnreadable && !stuck.save(some(1)));
    CHECK(disk.files["gripmap.dat"].size() == 9);
  }
  {
    // What version 0.1 wrote, before there were sessions, and 1.0.0, before
    // there was the cluster.
    std::string old = sealed(
        "gripmap 1\nsettings 1 0 0 0\nchecks 1 1 0 1 -1\nbest 512 640 640 0\nbest 0 0 0 0\n"
        "best 0 0 0 0\nbest 0 0 0 0\n");
    Kept was;
    const std::string last = sealed(
        "gripmap 2\nsettings 2 1 1 -1\nchecks 1 1 0 1 -1\nbest 512 640 640 0\nbest 0 0 0 0\n"
        "best 0 0 0 0\nbest 0 0 0 0\nsession 20261223 1541 12 15 512 0 0 0\n");
    CHECK(read_memory(last.data(), last.size(), &was) == kLoaded);
    CHECK(was.settings.accent == 2 && was.settings.side == -1 && !was.settings.cluster &&
          !was.settings.labels);
    CHECK(was.sessions == 1 && was.history[0].minutes == 12);
    CHECK(text(was).compare(0, 34, "gripmap 3\nsettings 2 1 1 -1 0 0\nch") == 0);
    CHECK(read_memory(old.data(), old.size(), &was) == kLoaded);
    CHECK(was.settings.accent == 1 && was.best[kLeftTurn].g == 0.512 && !was.sessions);
    // As much as there can be fits.
    Kept full;
    full.sessions = kHistory;
    for (unsigned i = 0; i < kHistory; ++i) {
      full.history[i].date = 20991231;
      full.history[i].time = 2359;
      full.history[i].minutes = 65535;
      full.history[i].trusted = 15;
      for (unsigned b = 0; b < kBests; ++b) full.history[i].g[b] = 1.999;
    }
    const std::string all = text(full);
    CHECK(all.size() < kMemoryRoom && read_memory(all.data(), all.size(), &was) == kLoaded);
    CHECK(was.sessions == kHistory && text(was) == all);
  }
  // The disk fails, or the power goes, at every step of a save: the old file or
  // the new one is there, whole.
  for (int cut = 0; cut < 2; ++cut)
    for (int stop = 0; stop < 4; ++stop) {
      FakeDisk disk;
      Memory m(disk);
      Kept k2;
      m.load(&k2);
      CHECK(m.save(some(1)));
      disk.step = 0;
      disk.stop = stop;
      disk.power_cut = cut;
      CHECK(m.save(some(2)) == (stop == 3));
      disk.stop = -1;
      Memory after(disk);
      CHECK(after.load(&k2) == kLoaded && (text(k2) == one || text(k2) == two));
    }
  printf("test_store: %u checks passed\n", checks_made);
}
