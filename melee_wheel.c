#include "melee_wheel.h"
#include "ai_order_internal.h"
#include "battalion_table_internal.h"
#include "battalion_types.h"
#include "general_table_internal.h"
#include "table_internal.h"
#include "unit_table_internal.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define WHEEL_RATE 0.004f
#define REDEPLOY_GAP 300.0f
#define MIN_PULL 1.0f
#define MOLD_LEASH 110.0f

static int melee_wheel_enabled(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        cached = !(off && strstr(off, "melee_wheel"));
    }
    return cached;
}

static _Bool target_position(const Table *tables, unsigned int idx, float *x, float *y) {
    const unsigned int target = tables->unit_tables.friendly_dynamic.target_idx[idx];
    const enum TargetType type = tables->unit_tables.friendly_dynamic.target_type[idx];
    if (target == -1U) return false;
    if (type == TARGET_UNIT) {
        if (!tables->unit_tables.enemy_dynamic.is_present[target] || tables->unit_tables.enemy_dynamic.hp[target] <= 0.0f) return false;
        *x = tables->unit_tables.enemy_dynamic.x[target];
        *y = tables->unit_tables.enemy_dynamic.y[target];
        return true;
    }
    if (type == TARGET_GENERAL) {
        if (!tables->general_tables.enemy_dynamic.is_present[target] || tables->general_tables.enemy_dynamic.hp[target] <= 0.0f) return false;
        *x = tables->general_tables.enemy_dynamic.x[target];
        *y = tables->general_tables.enemy_dynamic.y[target];
        return true;
    }
    return false;
}

static _Bool wheels(const Table *tables, unsigned int b, float general_x, float general_y) {
    if (!melee_wheel_enabled()) return false;
    if (tables->battalion_tables.friendly_static.is_ranged[b]) return false;
    if (tables->battalion_tables.friendly_static.battalion_type[b] == CAVALRY) return false;
    if (tables->battalion_tables.friendly_dynamic.lifecycle_state[b] != NORMAL) return false;
    if (tables->battalion_order.type[b] != ORDER_MOVE) return true;
    const float dx = tables->battalion_order.dest_x[b] - general_x;
    const float dy = tables->battalion_order.dest_y[b] - general_y;
    return dx * dx + dy * dy <= REDEPLOY_GAP * REDEPLOY_GAP;
}

_Bool melee_wheel_toward(const Table *tables, unsigned int b, unsigned int battalion_size, float general_x, float general_y, float *dir_x, float *dir_y, float *turn_rate) {
    if (!wheels(tables, b, general_x, general_y)) return false;
    float sum_x = 0.0f;
    float sum_y = 0.0f;
    unsigned int fighting = 0;
    for (unsigned int k = 0; k < battalion_size; k++) {
        const unsigned int idx = b * battalion_size + k;
        if (!tables->unit_tables.friendly_dynamic.is_present[idx]) continue;
        if (!tables->unit_tables.friendly_dynamic.is_engaged[idx]) continue;
        float tx = 0.0f;
        float ty = 0.0f;
        if (!target_position(tables, idx, &tx, &ty)) continue;
        sum_x += tx;
        sum_y += ty;
        fighting++;
    }
    if (fighting == 0) return false;
    *dir_x = sum_x / (float)fighting - general_x;
    *dir_y = sum_y / (float)fighting - general_y;
    if (*dir_x * *dir_x + *dir_y * *dir_y < MIN_PULL * MIN_PULL) return false;
    *turn_rate = WHEEL_RATE;
    return true;
}

_Bool melee_wheel_joins(const Table *tables, unsigned int idx, unsigned int battalion_size) {
    const unsigned int b = idx / battalion_size;
    if (!melee_wheel_enabled()) return false;
    if (tables->battalion_tables.friendly_static.is_ranged[b]) return false;
    if (tables->battalion_tables.friendly_dynamic.lifecycle_state[b] != NORMAL) return false;
    return tables->battalion_order.type[b] != ORDER_MOVE;
}

float melee_wheel_leash(float leash) {
    return melee_wheel_enabled() ? MOLD_LEASH : leash;
}
