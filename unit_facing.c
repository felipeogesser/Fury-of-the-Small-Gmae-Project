#include "unit_facing.h"
#include "battalion_table_internal.h"
#include "battalion_types.h"
#include "direction_types.h"
#include "general_table_internal.h"
#include "table_internal.h"
#include "unit_table_internal.h"
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define MOVE_SHARE 0.35f
#define TARGET_DEADBAND 2.0f
#define FACING_DEADBAND 0.3f
#define QUARTER_TURN 1.57079637f
#define TURN_HOLD_TICKS 12
#define MAX_UNITS 8192

static int unit_facing_enabled(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        cached = !(off && strstr(off, "unit_facing"));
    }
    return cached;
}

static _Bool target_x(const Table *tables, unsigned int i, float *x) {
    const unsigned int target = tables->unit_tables.friendly_dynamic.target_idx[i];
    const enum TargetType type = tables->unit_tables.friendly_dynamic.target_type[i];
    if (target == -1U) return false;
    if (type == TARGET_UNIT) {
        if (!tables->unit_tables.enemy_dynamic.is_present[target]) return false;
        *x = tables->unit_tables.enemy_dynamic.x[target];
        return true;
    }
    if (type == TARGET_GENERAL) {
        if (!tables->general_tables.enemy_dynamic.is_present[target]) return false;
        *x = tables->general_tables.enemy_dynamic.x[target];
        return true;
    }
    return false;
}

static float wanted_side(const Table *tables, unsigned int i, unsigned int battalion_size) {
    const unsigned int b = i / battalion_size;
    const float x = tables->unit_tables.friendly_dynamic.x[i];
    float tx = 0.0f;
    const _Bool routing = tables->battalion_tables.friendly_dynamic.lifecycle_state[b] == ROUTING;
    if (!routing && tables->unit_tables.friendly_dynamic.is_engaged[i] && target_x(tables, i, &tx)) {
        const float dx = tx - x;
        if (fabsf(dx) > TARGET_DEADBAND) return dx;
        return 0.0f;
    }
    const float vx = tables->unit_tables.friendly_dynamic.vec_x[i];
    if (routing) return vx;
    const float forward_x = cosf(tables->general_tables.friendly_dynamic.facing[b] * QUARTER_TURN);
    if (fabsf(forward_x) > FACING_DEADBAND) return forward_x;
    const float speed = tables->battalion_tables.friendly_dynamic.speed[b];
    if (fabsf(vx) > speed * MOVE_SHARE) return vx;
    return 0.0f;
}

static unsigned char *streak_for(const enum Direction *key) {
    static const enum Direction *keys[2];
    static unsigned char streaks[2][MAX_UNITS];
    for (unsigned int s = 0; s < 2; s++) if (keys[s] == key) return streaks[s];
    for (unsigned int s = 0; s < 2; s++) if (!keys[s]) { keys[s] = key; return streaks[s]; }
    return NULL;
}

_Bool unit_facing_update(Table *tables, unsigned int unit_count, unsigned int battalion_size) {
    if (!unit_facing_enabled()) return false;
    enum Direction *direction = tables->unit_tables.friendly_dynamic.direction;
    unsigned char *streak = streak_for(direction);
    for (unsigned int i = 0; i < unit_count; i++) {
        if (!tables->unit_tables.friendly_dynamic.is_present[i]) continue;
        const float side = wanted_side(tables, i, battalion_size);
        if (side == 0.0f) continue;
        const enum Direction wanted = (side > 0.0f) ? RIGHT : LEFT;
        if (wanted == direction[i] || !streak || i >= MAX_UNITS) {
            if (streak && i < MAX_UNITS) streak[i] = 0;
            direction[i] = wanted;
            continue;
        }
        if (++streak[i] < TURN_HOLD_TICKS) continue;
        streak[i] = 0;
        direction[i] = wanted;
    }
    return true;
}
