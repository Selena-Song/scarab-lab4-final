#ifndef PREF_SCARAB_PERIOD_PARAM_H
#define PREF_SCARAB_PERIOD_PARAM_H
#include "globals/global_types.h"
#define DEF_PARAM(name, variable, type, func, def, constant) extern const type variable;
#include "pref_scarab_period.param.def"
#undef DEF_PARAM
#endif
