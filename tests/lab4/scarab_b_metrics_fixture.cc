#include "debug/scarab_b_metrics.h"
#include <cstdint>
#include <cstring>
int main(int argc, char** argv) {
  if (argc!=3) return 2;
  if (!std::strcmp(argv[2],"reinit")) {
    bm_init(1,argv[1]); bm_start(50,50,100); bm_finish(60,60,120,1);
    bm_init(1,argv[1]); bm_finish(70,70,140,0);
    return 0;
  }
  if (!std::strcmp(argv[2],"disabled")) {
    bm_init(0,argv[1]); bm_start(50,50,100);
    bm_miss(0,0); bm_late(0,1,0); bm_finish(60,60,120,1);
    return 0;
  }
  if (std::strcmp(argv[2],"normal")) return 2;
  uintptr_t a=1,b=2,c=3,d=4;
  const void* aa=&a; const void* bb=&b; const void* cc=&c; const void* dd=&d;
  bm_init(1,argv[1]);
  bm_fill(0,aa,1,0); bm_use(0,aa,0); // warmup use cannot be re-counted
  bm_fill(0,bb,1,0); // warmup fill, first use in measurement is allowed
  bm_start(50,50,100);
  bm_use(0,aa,0); bm_use(0,bb,0); bm_use(0,bb,0);
  bm_fill(0,cc,1,0); bm_evict(0,cc); bm_evict(0,cc); // single unused outcome
  bm_late(0,0,0); bm_late(0,0,1); // repeat is excluded
  bm_fill(0,dd,1,1); bm_use(0,dd,0); bm_evict(0,dd); // late never becomes H/U
  bm_miss(0,0); bm_miss(0,1);
  bm_fill(1,aa,1,0); bm_use(1,aa,1); bm_use(1,aa,0); // off-path first-use stays separate
  bm_fill(1,bb,1,0); bm_fill(1,bb,0,0); bm_use(1,bb,0); // slot reuse clears stale state
  bm_fill(1,cc,1,0); bm_use(1,cc,0);
  bm_late(1,1,0); bm_fill(1,dd,1,1); bm_evict(1,dd);
  bm_miss(1,0); bm_finish(60,60,120,1); bm_finish(60,60,120,1);
  return 0;
}
