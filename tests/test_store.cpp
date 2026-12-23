// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "check.hpp"
#include "fake_disk.hpp"
#include "store/memory.hpp"

static Kept some(int n) {
  Kept k;
  k.settings.accent = static_cast<uint8_t>(n % 6);
  k.settings.metric = 1;
  k.settings.side = -1;
  k.calibration.forward = kMatches;
  k.calibration.side = kNoMatch;
  k.calibration.in_g = true;
  k.calibration.forward_sign = -1;
  k.best[kBraking].g = 0.941 + n * 0.001;
  k.best[kBraking].from_kmh = 98.2;
  k.best[kBraking].to_kmh = 35;
  k.best[kBraking].ms = 2400;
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
    const std::string newer = "gripmap 2\nwhatever\n";
    disk.files["gripmap.dat"].assign(newer.begin(), newer.end());
    Memory older(disk);
    CHECK(older.load(&fresh) == kNewer && !older.save(some(1)));
    CHECK(disk.files["gripmap.dat"].size() == newer.size());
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
