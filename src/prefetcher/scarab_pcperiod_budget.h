/* Conservative functional DATA-prefetch metadata, not whole-processor storage.
   Host-only cache provenance (PC/history/latency statistics) is not prediction
   state when HFilter/analysis/dynamic insertion are off. See docs/lab4/design.md. */
#ifndef SCARAB_PCPERIOD_BUDGET_H
#define SCARAB_PCPERIOD_BUDGET_H
#include <stdint.h>
typedef struct {
  uint64_t new_predictors, recent_filter, stock_stream, shared_queues;
  uint64_t framework_and_controls, cache_prefetch_bits, inflight_and_margin, total;
} SpBudget;
/* Fixed supported data-level layouts. Booleans describe exact parsed lists. */
static inline int sp_layout_supported(unsigned d_count, unsigned m_count,
                                     int d_period, int m_period, int m_stride) {
  return d_count <= 1 && m_count <= 1 &&
         d_count == (unsigned)!!d_period &&
         m_count == (unsigned)(!!m_period + !!m_stride);
}
static inline SpBudget sp_charge_stride(SpBudget b, unsigned instances, uint64_t entries,
                                       uint64_t entry_bytes, uint64_t core_bytes,
                                       uint64_t registry_bytes) {
  uint64_t bytes = instances ? instances * (entries * entry_bytes + core_bytes) + registry_bytes : 0;
  b.new_predictors += bytes;
  b.total += bytes;
  return b;
}
static inline SpBudget sp_budget(unsigned active, uint64_t engine_bytes, uint64_t filter_bytes,
                                uint64_t stream_bytes, uint64_t queue_slots, uint64_t queue_entry_bytes,
                                uint64_t cache_lines, uint64_t mshr_slots) {
  SpBudget b;
  b.new_predictors = active * engine_bytes;
  b.recent_filter = active ? filter_bytes : 0;
  b.stock_stream = stream_bytes;
  b.shared_queues = queue_slots * queue_entry_bytes;
  /* All registered type feedback/registry state + adapter pointers and control
     registers; no assumption that disabled type counters are free. */
  b.framework_and_controls = 8192;
  /* Full 8-bit simulator owner ID and four prefetch-state bits per data line. */
  b.cache_prefetch_bits = (cache_lines * 12 + 7) / 8;
  b.inflight_and_margin = mshr_slots * 32 + 4096;
  b.total = b.new_predictors + b.recent_filter + b.stock_stream + b.shared_queues +
            b.framework_and_controls + b.cache_prefetch_bits + b.inflight_and_margin;
  return b;
}
#endif
