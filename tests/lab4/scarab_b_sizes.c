#include <stdio.h>
#include "prefetcher/pref_stridepc.h"
#include "prefetcher/scarab_pcperiod_core.h"
int main(void) {
  printf("{\"stride_entry\":%zu,\"stride_core\":%zu,\"stride_registry\":%zu,"
         "\"period_engine\":%zu,\"period_filter\":%zu}\n",sizeof(StridePC_Table_Entry),
         sizeof(Pref_StridePC),sizeof(stridepc_prefetchers),sp_engine_bytes(),sp_filter_bytes());
  return 0;
}
