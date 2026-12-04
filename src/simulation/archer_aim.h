#ifndef ARCHER_AIM_H
#define ARCHER_AIM_H

#include "table_types.h"

unsigned int archer_aim_spread(const Table *tables, float x, float y, float range, unsigned int target_idx, unsigned int battalion_size);
_Bool archer_reach_ready(unsigned int present, unsigned int shooting, float center_distance2, float range, _Bool *decided);

void archer_lead(const Table *tables, unsigned int target_idx, unsigned int battalion_size, float *vec_x, float *vec_y);

#endif
