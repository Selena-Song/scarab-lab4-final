#include "debug/scarab_b_metrics.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <inttypes.h>
#include <map>
#include <string>

namespace {
struct Resident { bool prefetch, late, seen; };
struct Counts { uint64_t hit[2]{}, miss[2]{}, late[2]{}, unused = 0; };
bool enabled = false, active = false, finished = false;
uint64_t begin_inst = 0, begin_fetched = 0, begin_cycle = 0;
std::array<Counts,2> counts;
/* Keys are actual cache data slots, not addresses: reuse overwrites the entry.
   Storage is bounded by physical slots; invalidated slots cannot be hit until
   a fill overwrites them. This map is diagnostic only, never read by predictors. */
std::array<std::map<const void*,Resident>,2> resident;
std::string output;
}
extern "C" void bm_init(int on, const char* directory) {
  enabled = on; active = finished = false;
  begin_inst = begin_fetched = begin_cycle = 0;
  counts = {}; resident = {}; output = std::string(directory) + "/scarab_b_metrics.json";
  if (enabled) std::remove(output.c_str());
}
extern "C" void bm_start(uint64_t inst, uint64_t fetched, uint64_t cycle) {
  if (!enabled) return;
  if (active || finished) std::abort();
  begin_inst = inst; begin_fetched = fetched; begin_cycle = cycle; active = true;
}
extern "C" void bm_fill(unsigned level, const void* slot, int prefetch, int late) {
  if (!enabled || level >= 2) return;
  if (prefetch) resident[level][slot] = {true, bool(late), bool(late)};
  else resident[level].erase(slot);
}
extern "C" void bm_use(unsigned level, const void* slot, int offpath) {
  if (!enabled || level >= 2) return;
  auto it = resident[level].find(slot);
  if (it == resident[level].end() || it->second.seen) return;
  auto& r = it->second;
  r.seen = true;
  if (active && !r.late) ++counts[level].hit[bool(offpath)];
}
extern "C" void bm_evict(unsigned level, const void* slot) {
  if (!enabled || level >= 2) return;
  auto it = resident[level].find(slot);
  if (it == resident[level].end()) return;
  if (active && it->second.prefetch && !it->second.seen && !it->second.late) ++counts[level].unused;
  resident[level].erase(it);
}
extern "C" void bm_miss(unsigned level, int offpath) {
  if (active && level < 2) ++counts[level].miss[bool(offpath)];
}
extern "C" void bm_late(unsigned level, int offpath, int already) {
  if (active && level < 2 && !already) ++counts[level].late[bool(offpath)];
}
extern "C" void bm_finish(uint64_t inst, uint64_t fetched, uint64_t cycle, int complete) {
  if (!enabled || finished) return;
  FILE* f = std::fopen(output.c_str(), "w");
  if (!f) std::abort();
  std::fprintf(f,"{\"schema\":1,\"complete\":%s,\"start\":{\"instructions\":%" PRIu64
    ",\"fetched\":%" PRIu64 ",\"cycle\":%" PRIu64 "},\"end\":{\"instructions\":%" PRIu64
    ",\"fetched\":%" PRIu64 ",\"cycle\":%" PRIu64 "},\"levels\":{",
    complete && active ? "true" : "false",begin_inst,begin_fetched,begin_cycle,inst,fetched,cycle);
  for (unsigned i = 0; i < 2; ++i) {
    const auto& c = counts[i];
    std::fprintf(f,"%s\"%s\":{\"H\":%" PRIu64 ",\"H_off\":%" PRIu64 ",\"M\":%" PRIu64
      ",\"M_off\":%" PRIu64 ",\"L\":%" PRIu64 ",\"L_off\":%" PRIu64 ",\"U\":%" PRIu64
      ",\"shadow_slots\":%zu}",i ? "," : "",i ? "MLC" : "DCACHE",c.hit[0],c.hit[1],
      c.miss[0],c.miss[1],c.late[0],c.late[1],c.unused,resident[i].size());
  }
  std::fprintf(f,"}}\n");
  if (std::ferror(f) || std::fclose(f)) std::abort();
  active = false; finished = true;
}
