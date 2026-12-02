#include "scarab_pcperiod_core.h"
#include <array>
#include <algorithm>
#include <new>

namespace {
constexpr uint64_t MAX_LINE = (uint64_t{1} << 52) - 1;
constexpr unsigned SETS = SP_PC_ENTRIES / SP_WAYS;
constexpr unsigned EPOCH_SHIFT = 8, EPOCH_BITS = 10, TTL = 16;
constexpr uint64_t VALID = uint64_t{1} << 53;
struct Entry {
  uint64_t pc = 0, line = 0;
  std::array<int8_t, SP_HISTORY> deltas{};
  uint8_t head = 0, count = 0, period = 0, confidence = 0;
  bool valid = false;
};
static_assert(sizeof(Entry) == 40, "Update conservative storage audit if layout changes");
unsigned pc_set(uint64_t pc) { return unsigned((pc ^ (pc >> 7) ^ (pc >> 17)) & (SETS - 1)); }
int history(const Entry& e, unsigned back) { return e.deltas[(e.head + SP_HISTORY - back) % SP_HISTORY]; }
void append(Entry& e, int delta) {
  e.deltas[e.head] = int8_t(delta);
  e.head = (e.head + 1) % SP_HISTORY;
  if (e.count < SP_HISTORY) ++e.count;
}
unsigned repeated_period(const Entry& e, bool all_periods) {
  for (unsigned p = 1; p <= 8; ++p) {
    if (!all_periods && (p & (p - 1))) continue;
    if (e.count < 2 * p) continue;
    bool match = true;
    for (unsigned k = 1; k <= p; ++k) match &= history(e, k) == history(e, k + p);
    if (match) return p;
  }
  return 0;
}
bool advance(uint64_t& line, int delta) {
  if (delta > 0 && line > MAX_LINE - unsigned(delta)) return false;
  if (delta < 0 && line < unsigned(-delta)) return false;
  line = delta >= 0 ? line + unsigned(delta) : line - unsigned(-delta);
  return true;
}
}

struct SpFilter {
  std::array<uint64_t, SP_FILTER_ENTRIES> entries{};
  uint64_t last_cycle = 0;
  void clock(uint64_t cycle) {
    /* Clearing at generation wrap prevents ancient entries becoming young again. */
    if (cycle < last_cycle || (cycle >> (EPOCH_SHIFT + EPOCH_BITS)) !=
                             (last_cycle >> (EPOCH_SHIFT + EPOCH_BITS))) entries.fill(0);
    last_cycle = cycle;
  }
  size_t index(uint64_t line, unsigned dest) const {
    return (line ^ (line >> 11) ^ (uint64_t(dest) * 0x9e3779b9u)) % entries.size();
  }
  bool contains(uint64_t line, unsigned dest, uint64_t cycle) {
    clock(cycle);
    uint64_t value = entries[index(line, dest)];
    unsigned epoch = unsigned(cycle >> EPOCH_SHIFT) & 1023;
    unsigned age = (epoch - unsigned(value >> 54)) & 1023;
    return (value & VALID) && (value & MAX_LINE) == line && ((value >> 52) & 1) == dest && age < TTL;
  }
  void insert(uint64_t line, unsigned dest, uint64_t cycle) {
    clock(cycle);
    entries[index(line, dest)] = line | (uint64_t(dest) << 52) | VALID |
                                (((cycle >> EPOCH_SHIFT) & 1023) << 54);
  }
};

struct SpEngine {
  std::array<Entry, SP_PC_ENTRIES> pcs{};
  std::array<uint8_t, SETS> victims{};
  SpConfig config;
  SpFilter* filter;
  SpFeedback base{};
  SpFeedback previous{};
  SpStats stats{};
  bool feedback_initialized = false;
  uint8_t probe_progress = 0;
  explicit SpEngine(const SpConfig& c, SpFilter* f) : config(c), filter(f) {
    stats.degree = c.degree; stats.lookahead = c.lookahead;
  }
  Entry* lookup(uint64_t pc) {
    unsigned start = pc_set(pc) * SP_WAYS;
    for (unsigned i = 0; i < SP_WAYS; ++i)
      if (pcs[start + i].valid && pcs[start + i].pc == pc) return &pcs[start + i];
    return nullptr;
  }
  Entry& allocate(uint64_t pc, uint64_t line) {
    unsigned set = pc_set(pc), start = set * SP_WAYS, way = SP_WAYS;
    for (unsigned i = 0; i < SP_WAYS; ++i) if (!pcs[start + i].valid) { way = i; break; }
    if (way == SP_WAYS) { way = victims[set]; victims[set] = (way + 1) % SP_WAYS; }
    Entry& e = pcs[start + way]; e = Entry{}; e.pc = pc; e.line = line; e.valid = true; return e;
  }
  void feedback(const SpFeedback& now) {
    if (!feedback_initialized || now.sent < previous.sent || now.useful < previous.useful ||
        now.late < previous.late || now.unused < previous.unused) {
      if (feedback_initialized) ++stats.feedback_rebases;
      base = previous = now; feedback_initialized = true; return;
    }
    previous = now;
    uint64_t sent = now.sent - base.sent, useful = now.useful - base.useful;
    uint64_t unused = now.unused - base.unused, late = now.late - base.late;
    double resolved = double(useful) + double(unused);
    if (!config.adaptive || sent < config.feedback_window || resolved < 64) return;
    /* Resolved outcomes avoid classifying all in-flight prefetches as useless.
       Snapshot counters are private: never reset the shared framework counters. */
    double accuracy = double(useful) / resolved;
    if (accuracy < .4) stats.degree = stats.degree > 1 ? stats.degree / 2 : 0;
    else if (accuracy >= .8 && config.late_available && useful && double(late) / double(useful) >= .2)
      stats.lookahead = std::min(64u, stats.lookahead * 2);
    else if (accuracy >= .8) stats.degree = stats.degree ? std::min(4u, stats.degree * 2) : 1;
    base = now; ++stats.feedback_updates;
  }
};

extern "C" int sp_config_valid(const SpConfig* c) {
  return c && c->destination <= 1 && (c->degree == 0 || c->degree == 1 || c->degree == 2 || c->degree == 4) &&
         c->lookahead >= 1 && c->lookahead <= 64 && c->confidence >= 2 && c->confidence <= 7 &&
         c->adaptive <= 1 && c->feedback_window >= 128 && c->late_available <= 1 && c->all_periods <= 1;
}
extern "C" SpFilter* sp_filter_create(void) { return new(std::nothrow) SpFilter{}; }
extern "C" void sp_filter_destroy(SpFilter* f) { delete f; }
extern "C" SpEngine* sp_engine_create(const SpConfig* c, SpFilter* f) {
  return sp_config_valid(c) && f ? new(std::nothrow) SpEngine(*c, f) : nullptr;
}
extern "C" void sp_engine_destroy(SpEngine* e) { delete e; }
extern "C" void sp_observe(SpEngine* engine, uint64_t pc, uint64_t line, uint64_t cycle,
                           const SpFeedback* feedback, SpSend send, void* context) {
  if (!engine || !pc || line > MAX_LINE || !send) return;
  auto& s = *engine; ++s.stats.observations;
  if (feedback) s.feedback(*feedback);
  Entry* entry = s.lookup(pc);
  if (!entry) { s.allocate(pc, line); return; }
  Entry& e = *entry;
  if (e.line == line) return;
  ++s.stats.new_lines;
  bool probe = (++s.probe_progress == 64);
  if (probe) s.probe_progress = 0;
  bool bounded = line > e.line ? line - e.line <= 127 : e.line - line <= 127;
  int delta = bounded ? (line > e.line ? int(line - e.line) : -int(e.line - line)) : 0;
  e.line = line;
  if (!bounded) { e.head = e.count = e.period = e.confidence = 0; return; }
  bool correct = e.period && delta == history(e, e.period);
  append(e, delta);
  if (correct) e.confidence = std::min(7u, unsigned(e.confidence) + 1);
  else {
    e.period = repeated_period(e, s.config.all_periods);
    e.confidence = e.period ? 2 : 0;
  }
  if (!e.period || e.confidence < s.config.confidence) return;
  unsigned degree = s.stats.degree;
  if (!degree) { if (!probe) return; degree = 1; ++s.stats.probes; }
  uint64_t candidate = line;
  std::array<uint64_t, 4> emitted{};
  unsigned count = 0;
  for (unsigned step = 1; step < s.stats.lookahead + degree; ++step) {
    /* The next cycle starts at the oldest element of the most recent period. */
    int d = history(e, e.period - ((step - 1) % e.period));
    if (!advance(candidate, d) || (candidate >> 6) != (line >> 6)) {
      ++s.stats.boundary_stops; break;
    }
    if (step < s.stats.lookahead || candidate == line) continue;
    if (std::find(emitted.begin(), emitted.begin() + count, candidate) != emitted.begin() + count) continue;
    emitted[count++] = candidate;
    if (s.filter->contains(candidate, s.config.destination, cycle)) { ++s.stats.filtered; continue; }
    if (!send(context, candidate)) { ++s.stats.rejected; break; }
    ++s.stats.accepted;
    s.filter->insert(candidate, s.config.destination, cycle);
  }
}
extern "C" SpStats sp_stats(const SpEngine* e) { return e ? e->stats : SpStats{}; }
extern "C" unsigned sp_pc_period(const SpEngine* e, uint64_t pc) {
  if (!e) return 0;
  for (const auto& p : e->pcs) if (p.valid && p.pc == pc) return p.period;
  return 0;
}
extern "C" unsigned sp_pc_confidence(const SpEngine* e, uint64_t pc) {
  if (!e) return 0;
  for (const auto& p : e->pcs) if (p.valid && p.pc == pc) return p.confidence;
  return 0;
}
extern "C" size_t sp_entry_bytes(void) { return sizeof(Entry); }
extern "C" size_t sp_engine_bytes(void) { return sizeof(SpEngine); }
extern "C" size_t sp_filter_bytes(void) { return sizeof(SpFilter); }
