/* Artificial events only; this executable cannot run a Scarab workload. */
#include "prefetcher/scarab_pcperiod_core.h"
#include <cassert>
#include <cstdint>
#include <functional>
#include <iostream>
#include <vector>

struct Sink {
  std::vector<uint64_t> lines;
  bool admit = true;
  std::function<void(uint64_t)> check;
  static int send(void* p, uint64_t line) {
    auto& s = *static_cast<Sink*>(p);
    if (s.check) s.check(line);
    s.lines.push_back(line);
    return s.admit;
  }
};
struct Fixture {
  SpFilter* filter = sp_filter_create();
  std::vector<SpEngine*> engines;
  Sink sink;
  SpFeedback counters{};
  uint64_t cycle = 0;
  ~Fixture() { for (auto* e : engines) sp_engine_destroy(e); sp_filter_destroy(filter); }
  SpEngine* make(unsigned dest = 0, unsigned degree = 1, unsigned ahead = 2, bool adaptive = false) {
    SpConfig c{dest, degree, ahead, 4, unsigned(adaptive), 128, 1, 0};
    auto* e = sp_engine_create(&c, filter); assert(e); engines.push_back(e); return e;
  }
  void event(SpEngine* e, uint64_t pc, uint64_t line) {
    sp_observe(e, pc, line, cycle++, &counters, Sink::send, &sink);
  }
  void train(SpEngine* e, uint64_t pc = 0x100, uint64_t first = 100) {
    for (unsigned k = 0; k < 12; ++k) event(e, pc, first + k);
  }
};

static void arithmetic_bytes(int stride) {
  Fixture f; auto* e = f.make();
  int64_t byte = 0x200800;
  uint64_t current = 0;
  bool exact = false;
  unsigned checked = 0;
  f.sink.check = [&](uint64_t predicted) {
    assert((predicted >> 6) == ((current >> 6) >> 6));
    if (exact) { assert(predicted == uint64_t((int64_t(current) + 2 * stride) / 64)); ++checked; }
  };
  for (unsigned k = 0; k < 200; ++k, byte += stride) {
    current = uint64_t(byte);
    exact = k > 32 && sp_pc_period(e, 0x100) == 8;
    f.event(e, 0x100, current >> 6);
  }
  assert(sp_pc_period(e, 0x100) == 8); assert(checked > 50);
}
static void test_periods_and_duplicates() {
  for (auto pattern : {std::vector<int>{1}, {1,2}, {1,3,-1,2}, {1,1,2,1,2,2,1,2}}) {
    Fixture f; auto* e = f.make(); uint64_t line = 1024;
    for (unsigned k = 0; k < 100; ++k) {
      f.event(e, 0x100, line);
      f.event(e, 0x100, line); // same line never becomes a zero stride
      line += pattern[k % pattern.size()];
    }
    assert(sp_pc_period(e, 0x100) == pattern.size());
    assert(sp_pc_confidence(e, 0x100) == 7);
    assert(sp_stats(e).new_lines == 99);
  }
}
static void test_phase_change_and_large_jump() {
  Fixture f; auto* e = f.make(); f.train(e);
  assert(sp_pc_period(e, 0x100) == 1);
  auto before = sp_stats(e).accepted;
  f.event(e, 0x100, 110); // reversal immediately stops the old +1 model
  assert(sp_pc_confidence(e, 0x100) < 4); assert(sp_stats(e).accepted == before);
  for (unsigned k = 0; k < 10; ++k) f.event(e, 0x100, 109-k);
  assert(sp_pc_period(e, 0x100) == 1 && sp_pc_confidence(e, 0x100) == 7);
  f.event(e, 0x100, 10000); assert(sp_pc_period(e, 0x100) == 0);
}
static void test_boundaries() {
  constexpr uint64_t MAX_LINE = (uint64_t{1} << 52) - 1;
  for (unsigned mode = 0; mode < 3; ++mode) {
    Fixture f; auto* e = f.make(0,4,2);
    f.sink.check = [&](uint64_t target) { assert(target <= MAX_LINE); };
    for (unsigned k = 0; k < 10; ++k) {
      uint64_t line = mode == 0 ? 54 + k : mode == 1 ? 10-k : MAX_LINE-9+k;
      auto old = f.sink.lines.size(); f.event(e, 0x100, line);
      for (size_t i = old; i < f.sink.lines.size(); ++i) assert((f.sink.lines[i] >> 6) == (line >> 6));
    }
    assert(sp_stats(e).boundary_stops > 0);
  }
}
static void test_destination_ttl_wrap_and_rejection() {
  Fixture f; auto* a = f.make(); f.train(a);
  auto* b = f.make(); f.train(b); assert(sp_stats(b).filtered > 0);
  assert(sp_stats(b).accepted == 0);
  auto* m = f.make(1); f.train(m); assert(sp_stats(m).accepted > 0); // separate destination
  auto* expired = f.make(); f.cycle = 10000; f.train(expired); assert(sp_stats(expired).accepted > 0);
  auto* wrapped = f.make(); f.cycle = (1 << 18) + 10000; f.train(wrapped);
  assert(sp_stats(wrapped).accepted > 0); // no ancient stamp resurrected by epoch wrap
  Fixture rejected; auto* r = rejected.make(); rejected.sink.admit = false; rejected.train(r);
  assert(sp_stats(r).accepted == 0 && sp_stats(r).rejected > 0);
  auto* retry = rejected.make(); rejected.sink.admit = true; rejected.train(retry);
  assert(sp_stats(retry).accepted > 0); // failed queue admissions never poison the filter
}
static void test_budgeted_associativity_and_full_pc() {
  Fixture f; auto* e = f.make(); std::vector<uint64_t> keys;
  for (uint64_t pc = 1; keys.size() < 5; ++pc)
    if (((pc ^ (pc >> 7) ^ (pc >> 17)) & 127) == 0) keys.push_back(pc);
  for (unsigned i = 0; i < 4; ++i) f.train(e, keys[i]);
  for (unsigned i = 0; i < 4; ++i) assert(sp_pc_period(e, keys[i]) == 1);
  f.event(e, keys[4], 100); assert(sp_pc_period(e, keys[0]) == 0);
  f.train(e, 0x100); f.train(e, (uint64_t{1} << 48) | 0x100);
  assert(sp_pc_period(e, 0x100) == 1 && sp_pc_period(e, (uint64_t{1} << 48) | 0x100) == 1);
  auto observed = sp_stats(e).observations; f.event(e,0,100);
  f.event(e,1,uint64_t{1} << 52); assert(sp_stats(e).observations == observed);
}
static void test_degree_and_actual_send_feedback() {
  Fixture f; auto* e = f.make(0,1,2,true); f.train(e);
  /* Queue admission alone did not increase the supplied actual-send counter. */
  assert(sp_stats(e).accepted > 0 && sp_stats(e).feedback_updates == 0);
  f.counters = {127,110,40,17}; f.event(e,0x100,112); assert(sp_stats(e).lookahead == 2);
  f.counters = {128,110,40,18}; f.event(e,0x100,113);
  assert(sp_stats(e).lookahead == 4 && sp_stats(e).degree == 1);
  f.counters = {256,220,40,36}; f.event(e,0x100,114); assert(sp_stats(e).degree == 2);
  auto* independent = f.make(1,2,8,true); f.train(independent);
  assert(sp_stats(independent).degree == 2 && sp_stats(independent).lookahead == 8);
  f.counters = {384,220,40,164}; f.event(e,0x100,115); assert(sp_stats(e).degree == 1);
  f.counters = {512,220,40,292}; f.event(e,0x100,116); assert(sp_stats(e).degree == 0);
  auto sent = sp_stats(e).accepted;
  for (unsigned k = 0; k < 128; ++k) f.event(e,0x100,117+k);
  assert(sp_stats(e).accepted - sent <= 2 && sp_stats(e).probes >= 1);
  f.counters = {640,348,40,292}; f.event(e,0x100,245); assert(sp_stats(e).degree == 1);
  f.counters = {1,1,0,0}; f.event(e,0x100,246);
  assert(sp_stats(e).feedback_rebases == 1 && sp_stats(e).degree == 1);
  f.counters = {257,2,0,0}; f.event(e,0x100,247);
  assert(sp_stats(e).degree == 1); // unresolved requests are not instantly useless
}
static void test_config_and_storage() {
  SpConfig c{0,1,2,4,1,128,1,0}; assert(sp_config_valid(&c));
  c.degree = 3; assert(!sp_config_valid(&c)); c.degree = 1;
  c.lookahead = 0; assert(!sp_config_valid(&c)); c.lookahead = 65; assert(!sp_config_valid(&c));
  c.lookahead = 2; c.destination = 2; assert(!sp_config_valid(&c)); c.destination = 0;
  c.confidence = 8; assert(!sp_config_valid(&c)); c.confidence = 4;
  c.feedback_window = 127; assert(!sp_config_valid(&c));
  assert(!sp_engine_create(&c,nullptr));
  assert(sp_entry_bytes() == 40 && sp_engine_bytes() < 22000 && sp_filter_bytes() < 13000);
}
static void test_final_confidence_two_example() {
  Fixture f;
  SpConfig c{0,1,2,2,1,128,1,0};
  auto* e = sp_engine_create(&c, f.filter);
  assert(e); f.engines.push_back(e);
  for (uint64_t line : {100u,101u,104u,105u,108u}) f.event(e,0x100,line);
  assert(sp_pc_period(e,0x100)==2 && sp_pc_confidence(e,0x100)==2);
  assert(f.sink.lines==std::vector<uint64_t>{112});
}
int main() {
  test_final_confidence_two_example();
  arithmetic_bytes(72); arithmetic_bytes(-216); arithmetic_bytes(-104);
  test_periods_and_duplicates(); test_phase_change_and_large_jump(); test_boundaries();
  test_destination_ttl_wrap_and_rejection(); test_budgeted_associativity_and_full_pc();
  test_degree_and_actual_send_feedback(); test_config_and_storage();
  std::cout << "Original predictor checks and final confidence-two example passed; no Scarab simulation\n";
  std::cout << "entry=" << sp_entry_bytes() << " engine=" << sp_engine_bytes()
            << " filter=" << sp_filter_bytes() << '\n';
}
