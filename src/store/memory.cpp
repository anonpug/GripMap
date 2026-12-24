// SPDX-License-Identifier: MPL-2.0
#include "store/memory.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace grip {
namespace {

const char kFile[] = "gripmap.dat", kNew[] = "gripmap.new", kBad[] = "gripmap.bad";

uint32_t digest(const char* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<unsigned char>(p[i])) * 16777619u;
  return h;
}

int whole(double v) {
  return static_cast<int>(v + 0.5);
}

/* The whole numbers of one line, `name` first; false when it is another line,
 * or one of them is outside `least` to `most`. */
bool numbers(const char** at, const char* name, long* out, unsigned count, long least, long most) {
  const size_t n = strlen(name);
  if (strncmp(*at, name, n)) return false;
  const char* p = *at + n;
  for (unsigned i = 0; i < count; ++i) {
    if (*p != ' ') return false;
    char* end = NULL;
    out[i] = strtol(p + 1, &end, 10);
    if (end == p + 1 || out[i] < least || out[i] > most) return false;
    p = end;
  }
  if (*p != '\n') return false;
  *at = p + 1;
  return true;
}

}  // namespace

size_t write_memory(const Kept& k, char* out) {
  int n =
      snprintf(out, kMemoryRoom, "gripmap 3\nsettings %d %d %d %d %d %d\nchecks %d %d %d %d %d\n",
               k.settings.accent, k.settings.metric, k.settings.ring, k.settings.side,
               k.settings.cluster, k.settings.labels, k.calibration.forward, k.calibration.side,
               k.calibration.in_g ? 1 : 0, k.calibration.forward_sign, k.calibration.side_sign);
  for (unsigned i = 0; i < kBests; ++i)  // thousandths of g, tenths of km/h
    n += snprintf(out + n, kMemoryRoom - static_cast<size_t>(n), "best %d %d %d %lu\n",
                  whole(k.best[i].g * 1000), whole(k.best[i].from_kmh * 10),
                  whole(k.best[i].to_kmh * 10), static_cast<unsigned long>(k.best[i].ms));
  for (unsigned i = 0; i < k.sessions && i < kHistory; ++i) {
    const Entry& e = k.history[i];
    n += snprintf(out + n, kMemoryRoom - static_cast<size_t>(n),
                  "session %lu %u %u %u %d %d %d %d\n", static_cast<unsigned long>(e.date), e.time,
                  e.minutes, e.trusted, whole(e.g[0] * 1000), whole(e.g[1] * 1000),
                  whole(e.g[2] * 1000), whole(e.g[3] * 1000));
  }
  const unsigned long sum = digest(out, static_cast<size_t>(n));
  n += snprintf(out + n, kMemoryRoom - static_cast<size_t>(n), "end %08lx\n", sum);
  return static_cast<size_t>(n);
}

Loaded read_memory(const char* text, size_t size, Kept* kept) {
  char copy[kMemoryRoom + 1];
  if (size > kMemoryRoom || size < 10 || memcmp(text, "gripmap ", 8)) return kDamaged;
  memcpy(copy, text, size);
  copy[size] = 0;
  const long version = strtol(copy + 8, NULL, 10);
  if (version > 3) return kNewer;
  const char* end = strstr(copy, "\nend ");
  char sum[16] = "";
  if (end)
    snprintf(sum, sizeof(sum), "end %08lx\n",
             static_cast<unsigned long>(digest(copy, static_cast<size_t>(++end - copy))));
  if (version < 1 || strlen(copy) != size || !end || strcmp(end, sum)) return kDamaged;
  const char* at = strchr(copy, '\n') + 1;
  Kept k;
  long v[8];
  v[4] = v[5] = 0;  // not in versions 1 and 2
  if (!numbers(&at, "settings", v, version < 3 ? 4 : 6, -1, kAccents - 1) || v[0] < 0 || v[1] < 0 ||
      v[1] > 1 || v[2] < 0 || v[2] > 1 || v[3] > 1 || v[4] < 0 ||
      v[4] >= static_cast<long>(kLooks) || v[5] < 0 || v[5] > 1)
    return kDamaged;
  k.settings.accent = static_cast<uint8_t>(v[0]);
  k.settings.metric = static_cast<uint8_t>(v[1]);
  k.settings.ring = static_cast<uint8_t>(v[2]);
  k.settings.side = static_cast<int8_t>(v[3]);
  k.settings.cluster = static_cast<uint8_t>(v[4]);
  k.settings.labels = static_cast<uint8_t>(v[5]);
  if (!numbers(&at, "checks", v, 5, -1, kNoMatch) || v[0] < 0 || v[1] < 0 || v[2] < 0 || v[2] > 1 ||
      (v[3] != 1 && v[3] != -1) || (v[4] != 1 && v[4] != -1))
    return kDamaged;
  k.calibration.forward = static_cast<Verdict>(v[0]);
  k.calibration.side = static_cast<Verdict>(v[1]);
  k.calibration.in_g = v[2] == 1;
  k.calibration.forward_sign = static_cast<int8_t>(v[3]);
  k.calibration.side_sign = static_cast<int8_t>(v[4]);
  for (unsigned i = 0; i < kBests; ++i) {
    if (!numbers(&at, "best", v, 4, 0, 100000000)) return kDamaged;
    k.best[i].g = static_cast<double>(v[0]) / 1000;
    k.best[i].from_kmh = static_cast<double>(v[1]) / 10;
    k.best[i].to_kmh = static_cast<double>(v[2]) / 10;
    k.best[i].ms = static_cast<uint32_t>(v[3]);
  }
  // Version 1 had no sessions.
  while (version > 1 && at < end && k.sessions < kHistory) {
    if (!numbers(&at, "session", v, 8, 0, 99991231) || v[1] > 2359 || v[1] % 100 > 59 ||
        v[2] > 65535 || v[3] > 15)
      return kDamaged;
    Entry& e = k.history[k.sessions++];
    e.date = static_cast<uint32_t>(v[0]);
    e.time = static_cast<uint16_t>(v[1]);
    e.minutes = static_cast<uint16_t>(v[2]);
    e.trusted = static_cast<uint8_t>(v[3]);
    for (unsigned i = 0; i < kBests; ++i) e.g[i] = static_cast<double>(v[4 + i]) / 1000;
  }
  if (at != end) return kDamaged;
  *kept = k;
  return kLoaded;
}

Loaded Memory::load(Kept* kept) {
  char text[kMemoryRoom + 1];
  size_t size = 0;
  may_save_ = false;
  const DiskResult got = disk_.read(kFile, reinterpret_cast<uint8_t*>(text), kMemoryRoom, &size);
  if (got == kDiskError) return kUnreadable;
  Loaded out = kFirstRun;
  if (got == kDiskOk) out = read_memory(text, size, kept);
  // It may hold something that can still be saved by hand: never written over.
  if (out == kDamaged && disk_.rename(kFile, kBad) != kDiskOk) return kUnreadable;
  may_save_ = out != kNewer;
  return out;
}

/* The old file stays whole until the new one is on the disk. */
bool Memory::save(const Kept& kept) {
  char text[kMemoryRoom];
  if (!may_save_) return false;
  const size_t size = write_memory(kept, text);
  if (disk_.write(kNew, reinterpret_cast<const uint8_t*>(text), size) != kDiskOk) return false;
  const bool moved = disk_.rename(kNew, kFile) == kDiskOk;
  return disk_.settle() == kDiskOk && moved;
}

}  // namespace grip
