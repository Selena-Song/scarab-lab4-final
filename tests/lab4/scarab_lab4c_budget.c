#include <assert.h>
#include <stdio.h>
#include "prefetcher/scarab_pcperiod_budget.h"
int main(void) {
  assert(sp_layout_supported(0,0,0,0,0));
  assert(sp_layout_supported(1,0,1,0,0));
  assert(sp_layout_supported(0,1,0,1,0));
  assert(sp_layout_supported(1,1,1,1,0));
  assert(sp_layout_supported(1,1,1,0,1));
  assert(!sp_layout_supported(2,1,1,0,1));
  assert(!sp_layout_supported(1,1,0,0,1));
  assert(!sp_layout_supported(0,1,0,1,1));
  assert(!sp_layout_supported(0,0,0,1,0));
  SpBudget base=sp_budget(0,20800,12296,2112,224,80,82686,112);
  assert(base.total==159933);
  assert(sp_charge_stride(base,1,1024,72,24,24).total==233709);
  assert(sp_charge_stride(base,1,512,72,24,24).total==196845);
  SpBudget period=sp_budget(1,20800,12296,2112,224,80,82686,112);
  assert(sp_charge_stride(period,1,512,72,24,24).total==229941);
  /* Round2's additional mode controls include an 8-byte conservative charge. */
  assert(sp_charge_stride(period,1,512,72,24,24).total+8==229949);
  assert(sp_charge_stride(period,1,512,72,24,24).total+8<=250000);
  assert(sp_charge_stride(period,1,1024,72,24,24).total==266805);
  assert(sp_charge_stride(period,1,1024,72,24,24).total>250000);
  puts("Supported layouts, invalid layouts and mixed-budget bounds passed");
}
