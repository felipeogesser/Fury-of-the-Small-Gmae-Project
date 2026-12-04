#ifndef CAVALRY_CHARGE_H
#define CAVALRY_CHARGE_H

#include "table_types.h"

_Bool is_cavalry_collapsed(const Table *tables, unsigned int b, unsigned int battalion_size);
void steer_collapsed_cavalry(Table *tables, const unsigned int battalion_count,
                        const unsigned int unit_count, const unsigned int battalion_size,
                        const float unit_w, const float unit_h, const float catch_up);

#endif
