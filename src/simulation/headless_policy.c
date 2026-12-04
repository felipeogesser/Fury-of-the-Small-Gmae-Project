#include "headless_policy.h"
#include "battalion_table_types.h"
#include "battalion_types.h"
#include "table_internal.h"
#include <math.h>
#include <stdbool.h>

#define CAVALRY_SIGHT 700.0f
#define INFANTRY_SIGHT 300.0f

static void consider(float x, float y, float ex, float ey, float *best, float *tx, float *ty) {
    const float dx = ex - x;
    const float dy = ey - y;
    const float d = dx * dx + dy * dy;
    if (d < *best) {
        *best = d;
        *tx = ex;
        *ty = ey;
    }
}

static _Bool nearest_standing_enemy(const Table *tables, unsigned int battalion_count, unsigned int battalion_size,
                        float x, float y, float sight, float *tx, float *ty) {
    float best = sight * sight;
    _Bool found = false;
    for (unsigned int e = 0; e < battalion_count; e++) {
        if (!tables->battalion_tables.enemy_dynamic.is_present[e]) continue;
        if (tables->battalion_tables.enemy_dynamic.lifecycle_state[e] == ROUTING) continue;
        const float before = best;
        for (unsigned int k = 0; k < battalion_size; k++) {
            const unsigned int u = e * battalion_size + k;
            if (!tables->unit_tables.enemy_dynamic.is_present[u] || tables->unit_tables.enemy_dynamic.hp[u] <= 0.0f) continue;
            consider(x, y, tables->unit_tables.enemy_dynamic.x[u], tables->unit_tables.enemy_dynamic.y[u], &best, tx, ty);
        }
        if (tables->general_tables.enemy_dynamic.is_present[e] && tables->general_tables.enemy_dynamic.hp[e] > 0.0f) {
            consider(x, y, tables->general_tables.enemy_dynamic.x[e], tables->general_tables.enemy_dynamic.y[e], &best, tx, ty);
        }
        found |= best < before;
    }
    return found;
}

void update_headless_mode(Table *tables, unsigned int b, unsigned int battalion_count, unsigned int battalion_size) {
    enum HeadlessMovementMode *mode = &tables->battalion_tables.friendly_dynamic.headless_movement_mode[b];
    *mode = HEADLESS_HOLD;
    if (tables->battalion_tables.friendly_static.is_ranged[b]) return;
    if (tables->battalion_tables.friendly_dynamic.lifecycle_state[b] != NORMAL) return;
    const _Bool is_cavalry = tables->battalion_tables.friendly_static.battalion_type[b] == CAVALRY;
    const float sight = is_cavalry ? CAVALRY_SIGHT : INFANTRY_SIGHT;
    const float x = tables->battalion_tables.friendly_dynamic.x[b];
    const float y = tables->battalion_tables.friendly_dynamic.y[b];
    float tx = x, ty = y;
    if (!nearest_standing_enemy(tables, battalion_count, battalion_size, x, y, sight, &tx, &ty)) return;
    *mode = HEADLESS_CHARGE;
    tables->battalion_tables.friendly_dynamic.target_x[b] = tx;
    tables->battalion_tables.friendly_dynamic.target_y[b] = ty;
}
