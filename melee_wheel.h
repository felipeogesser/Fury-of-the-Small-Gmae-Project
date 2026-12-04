#ifndef MELEE_WHEEL_H
#define MELEE_WHEEL_H

#include "table_types.h"

_Bool melee_wheel_toward(const Table *tables, unsigned int b, unsigned int battalion_size, float general_x, float general_y, float *dir_x, float *dir_y, float *turn_rate);
_Bool melee_wheel_joins(const Table *tables, unsigned int idx, unsigned int battalion_size);

float melee_wheel_leash(float leash);

#endif
