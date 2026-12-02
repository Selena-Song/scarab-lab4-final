#ifndef PREF_SCARAB_PERIOD_H
#define PREF_SCARAB_PERIOD_H
#include "prefetcher/pref_common.h"
void pref_scarab_d_init(HWP* hwp);
void pref_scarab_m_init(HWP* hwp);
void pref_scarab_d_done(void);
void pref_scarab_m_done(void);
void pref_scarab_d_access(Addr line_addr, Addr pc);
void pref_scarab_m_access(uns8 proc_id, Addr line_addr, Addr pc, uns32 history);
#endif
