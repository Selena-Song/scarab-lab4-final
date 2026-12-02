/* Fixed-size online PC-period predictor. No Scarab/trace dependencies. */
#ifndef SCARAB_PCPERIOD_CORE_H
#define SCARAB_PCPERIOD_CORE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { SP_PC_ENTRIES = 512, SP_WAYS = 4, SP_HISTORY = 16, SP_FILTER_ENTRIES = 1536 };
typedef struct SpEngine SpEngine;
typedef struct SpFilter SpFilter;
typedef struct {
  unsigned destination; /* 0 DCACHE, 1 MLC */
  unsigned degree;      /* 0,1,2,4 */
  unsigned lookahead;   /* first predicted step, 1..64 */
  unsigned confidence;  /* 2..7; default 4 */
  unsigned adaptive;
  unsigned feedback_window; /* minimum actual sends, >=128 */
  unsigned late_available;
  unsigned all_periods; /* 0: 1/2/4/8, 1: all periods 1..8 */
} SpConfig;
typedef struct { uint64_t sent, useful, late, unused; } SpFeedback;
typedef struct {
  uint64_t observations, new_lines, accepted, rejected, filtered, boundary_stops;
  uint64_t feedback_updates, feedback_rebases, probes;
  unsigned degree, lookahead;
} SpStats;
/* Return nonzero for queue admission/match, NOT necessarily an actual send. */
typedef int (*SpSend)(void* context, uint64_t line_index);
int sp_config_valid(const SpConfig* config);
SpFilter* sp_filter_create(void);
void sp_filter_destroy(SpFilter* filter);
SpEngine* sp_engine_create(const SpConfig* config, SpFilter* filter);
void sp_engine_destroy(SpEngine* engine);
void sp_observe(SpEngine* engine, uint64_t pc, uint64_t line_index, uint64_t cycle,
                const SpFeedback* feedback, SpSend send, void* context);
SpStats sp_stats(const SpEngine* engine);
/* Inspection is used only by artificial-event checks, never to predict. */
unsigned sp_pc_period(const SpEngine* engine, uint64_t pc);
unsigned sp_pc_confidence(const SpEngine* engine, uint64_t pc);
size_t sp_entry_bytes(void);
size_t sp_engine_bytes(void);
size_t sp_filter_bytes(void);
#ifdef __cplusplus
}
#endif
#endif
