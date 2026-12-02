#ifndef CHARGE_MOMENTUM_H
#define CHARGE_MOMENTUM_H

#include "table_types.h"

void charge_momentum_reset(void);
void charge_momentum_track(const Table *tables, unsigned int b, unsigned int battalion_size, float dt);
_Bool charge_momentum_ready(const Table *tables, unsigned int b);
void charge_momentum_land(const Table *tables, unsigned int b);

#endif
