#ifndef CAVALRY_IMPACT_H
#define CAVALRY_IMPACT_H

#include "table_types.h"

void cavalry_impact_reset(void);
void cavalry_impact_crawl(Table *tables, unsigned int battalion_count, unsigned int battalion_size);
void cavalry_impact_step(Table *tables, unsigned int battalion_count, unsigned int battalion_size);
_Bool cavalry_impact_holds_fire(const Table *tables, unsigned int b);
_Bool cavalry_impact_has_landed(const Table *tables, unsigned int b);
void cavalry_impact_hold_orders(Table *tables, unsigned int battalion_count);

#endif
