#include "charge_state.h"
#include "table_internal.h"
#include <stdbool.h>

_Bool is_charge_broken(const Table *tables, unsigned int i, unsigned int battalion_count) {
    if (tables->battalion_order.type[i] != ORDER_ATTACK) return true;
    if (!tables->battalion_tables.friendly_dynamic.is_controllable[i]) return true;
    const unsigned int target = tables->battalion_tables.friendly_dynamic.target_battalion_idx[i];
    if (target >= battalion_count) return true;
    return !tables->battalion_tables.enemy_dynamic.is_present[target];
}
