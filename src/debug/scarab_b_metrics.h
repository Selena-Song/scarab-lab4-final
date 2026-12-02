/* Report-only observer. No state is returned to the simulated machine. */
#ifndef SCARAB_B_METRICS_H
#define SCARAB_B_METRICS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void bm_init(int enabled, const char* directory);
void bm_start(uint64_t instructions, uint64_t fetched, uint64_t cycle);
void bm_fill(unsigned level, const void* slot, int prefetch, int late);
void bm_use(unsigned level, const void* slot, int offpath);
void bm_evict(unsigned level, const void* slot);
void bm_miss(unsigned level, int offpath);
void bm_late(unsigned level, int offpath, int already);
void bm_finish(uint64_t instructions, uint64_t fetched, uint64_t cycle, int complete);
#ifdef __cplusplus
}
#endif
#endif
