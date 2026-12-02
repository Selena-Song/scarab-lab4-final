/* Existing HWP adapter only: no cache, queue, timing or observer changes. */
#include "prefetcher/pref_scarab_period.h"
#include "prefetcher/pref_scarab_period.param.h"
#include "prefetcher/scarab_pcperiod_core.h"
#include "prefetcher/scarab_pcperiod_budget.h"
#include "prefetcher/pref_stream.h"
#include "prefetcher/stream.param.h"
#include "prefetcher/pref_stridepc.h"
#include "prefetcher/pref_stridepc.param.h"
#include "prefetcher/pref.param.h"
#include "prefetcher/l2l1pref.param.h"
#include "globals/assert.h"
#include "globals/global_vars.h"
#include "general.param.h"
#include "memory/memory.param.h"
#include <string.h>

static SpEngine* engines[2];
static HWP_Info* infos[2];
static SpFilter* recent_filter;

static void check_budget(void) {
  unsigned active = (PREF_NUM_DCACHE_PREFETCHERS && !strcmp(PREF_DCACHE_PREFETCHERS, "TYPE_SCARAB_REG_D,DEST_DCACHE")) +
                    (PREF_NUM_MLC_PREFETCHERS && !strcmp(PREF_MLC_PREFETCHERS, "TYPE_SCARAB_REG_M,DEST_MLC"));
  unsigned stride = PREF_NUM_MLC_PREFETCHERS && !strcmp(PREF_MLC_PREFETCHERS, "TYPE_STRIDEPC,DEST_MLC");
  uint64_t lines = (DCACHE_SIZE + 63ULL) / 64 + (MLC_SIZE + 63ULL) / 64 + (L1_SIZE + 63ULL) / 64;
  SpBudget b = sp_budget(active, sp_engine_bytes(), sp_filter_bytes(),
    sizeof(Pref_Stream) + STREAM_BUFFER_N * sizeof(Stream_Buffer) + TRAIN_FILTER_SIZE * sizeof(Addr) + 64,
    (uint64_t)PREF_DL0REQ_QUEUE_SIZE + PREF_UMLC_REQ_QUEUE_SIZE + PREF_UL1REQ_QUEUE_SIZE,
    sizeof(Pref_Mem_Req) + sizeof(List_Entry), lines,
    (uint64_t)ICACHE_MSHRS + DCACHE_MSHRS + MLC_MSHRS + L1_MSHRS);
  ASSERTUM(0, !stride || (PREF_STRIDEPC_TABLE_N > 0 && PREF_STRIDEPC_TABLE_N <= 1024),
          "Unsupported stride table capacity in mixed configuration\n");
  b = sp_charge_stride(b, stride, PREF_STRIDEPC_TABLE_N, sizeof(StridePC_Table_Entry),
                       sizeof(Pref_StridePC), sizeof(stridepc_prefetchers));
  /* Additional mode controls: conservative 8-byte charge, including padding. */
  b.framework_and_controls += 8;
  b.total += 8;
  ASSERTUM(0, b.total <= 250000, "scarab data-prefetch metadata exceeds conservative 250000 B budget\n");
}

static void init_engine(HWP* hwp, unsigned dest) {
  if (!pref_hwp_enabled(hwp)) return;
  ASSERTUM(0, NUM_CORES == 1 && DCACHE_LINE_SIZE == 64 && MLC_LINE_SIZE == 64 && L1_LINE_SIZE == 64,
          "scarab PC-period v1 supports the fixed single-core/64B-line protocol\n");
  ASSERTUM(0, PREF_NUM_L1_PREFETCHERS == 1 && !strcmp(PREF_L1_PREFETCHERS, "TYPE_STREAM,DEST_L1") &&
          sp_layout_supported(PREF_NUM_DCACHE_PREFETCHERS, PREF_NUM_MLC_PREFETCHERS,
            !strcmp(PREF_DCACHE_PREFETCHERS, "TYPE_SCARAB_REG_D,DEST_DCACHE"),
            !strcmp(PREF_MLC_PREFETCHERS, "TYPE_SCARAB_REG_M,DEST_MLC"),
            !strcmp(PREF_MLC_PREFETCHERS, "TYPE_STRIDEPC,DEST_MLC")),
          "Unsupported data-prefetch layout; budget covers dedicated period instances or MLC stride\n");
  ASSERTUM(0, !PREF_HFILTER_ON && !PREF_POLBV_ON && !PREF_ANALYZE_LOAD && !PREF_DHAL && !PREF_THROTTLEFB_ON,
          "scarab PC-period requires baseline feedback/filter policy; its controller is private\n");
  ASSERTUM(0, !STREAM_PREFETCH_ON && !L2L1PREF_ON && !DC_PREF_CACHE_ENABLE && !IC_PREF_CACHE_ENABLE &&
          !PREF_DL0REQ_QUEUE_OVERWRITE_ON_FULL && !PREF_UMLC_REQ_QUEUE_OVERWRITE_ON_FULL,
          "scarab PC-period budget requires baseline auxiliary buffers and demand-level queue policy\n");
  for (unsigned level = 0; level < PREF_TRAIN_LEVEL_NUM; ++level)
    ASSERTUM(0, pref_hwp_instance_enabled(hwp, level) == (level == dest),
            "scarab_reg_d/m require independent matching training levels\n");
  ASSERTUM(0, pref_hwp_instance_dest(hwp, dest) == (dest ? PREF_TO_UMLC : PREF_TO_DCACHE),
          "scarab_reg_d/m require their matching destinations\n");
  ASSERTU(0, !engines[dest]);
  SpConfig config = {dest,
    dest ? SCARAB_REG_M_DEGREE : SCARAB_REG_D_DEGREE,
    dest ? SCARAB_REG_M_LOOKAHEAD : SCARAB_REG_D_LOOKAHEAD,
    dest ? SCARAB_REG_M_CONFIDENCE : SCARAB_REG_D_CONFIDENCE,
    dest ? SCARAB_REG_M_ADAPTIVE : SCARAB_REG_D_ADAPTIVE,
    dest ? SCARAB_REG_M_WINDOW : SCARAB_REG_D_WINDOW,
    1, /* generic memory demand/prefetch merge bookkeeping is keyed by HWP ID */
    dest ? SCARAB_REG_M_ALL_PERIODS : SCARAB_REG_D_ALL_PERIODS};
  ASSERTUM(0, sp_config_valid(&config), "Invalid scarab PC-period settings\n");
  check_budget();
  if (!recent_filter) recent_filter = sp_filter_create();
  ASSERTU(0, recent_filter);
  engines[dest] = sp_engine_create(&config, recent_filter);
  ASSERTU(0, engines[dest]);
  infos[dest] = hwp->hwp_info;
  hwp->hwp_info->enabled = TRUE;
}

static int send_line(void* context, uint64_t line) {
  unsigned dest = *(unsigned*)context;
  return pref_addto_dest_req_queue(0, dest ? PREF_TO_UMLC : PREF_TO_DCACHE, line, infos[dest]->id);
}
static void access(unsigned dest, Addr line_addr, Addr pc) {
  if (!engines[dest] || !pc || pc == ADDR_INVALID) return;
  HWP_Info* info = infos[dest];
  /* PREF_UPDATE_INTERVAL may reset these counters (baseline: 8192 LLC
     evictions). The core discards/reset-rebases such windows without writes. */
  SpFeedback feedback = {info->curr_sent_core[0], info->curr_useful_core[0],
                         info->curr_late_core[0], info->curr_unused_core[0]};
  sp_observe(engines[dest], pc, line_addr >> 6, cycle_count, &feedback, send_line, &dest);
}
static void done_engine(unsigned dest) {
  sp_engine_destroy(engines[dest]); engines[dest] = NULL; infos[dest] = NULL;
  if (!engines[0] && !engines[1]) { sp_filter_destroy(recent_filter); recent_filter = NULL; }
}
void pref_scarab_d_init(HWP* hwp) { init_engine(hwp, 0); }
void pref_scarab_m_init(HWP* hwp) { init_engine(hwp, 1); }
void pref_scarab_d_done(void) { done_engine(0); }
void pref_scarab_m_done(void) { done_engine(1); }
void pref_scarab_d_access(Addr line_addr, Addr pc) { access(0, line_addr, pc); }
void pref_scarab_m_access(uns8 proc_id, Addr line_addr, Addr pc, uns32 history) {
  (void)history;
  ASSERTU(0, proc_id == 0);
  access(1, line_addr, pc);
}
