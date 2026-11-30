#include "archer_aim.h"
#include "rng.h"
#include "table_internal.h"
#include "unit_table_internal.h"
#include "general_table_internal.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SQUAD 256
#define REACH_SHARE 0.9f
#define CLOSE_FRACTION 0.45f

static int flag_on(const char *name, int *cached) {
    if (*cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        *cached = !(off && strstr(off, name));
    }
    return *cached;
}

unsigned int archer_aim_spread(const Table *tables, float x, float y, float range, unsigned int target_idx, unsigned int battalion_size) {
    static int cached = -1;
    if (!flag_on("archer_spread", &cached)) return target_idx;
    if (target_idx == -1U || battalion_size == 0 || battalion_size > MAX_SQUAD) return target_idx;
    const unsigned int first = (target_idx / battalion_size) * battalion_size;
    unsigned int candidates[MAX_SQUAD];
    unsigned int count = 0;
    const float reach2 = range * range;
    for (unsigned int k = 0; k < battalion_size; k++) {
        const unsigned int idx = first + k;
        if (!tables->unit_tables.enemy_dynamic.is_present[idx]) continue;
        if (tables->unit_tables.enemy_dynamic.hp[idx] <= 0.0f) continue;
        const float dx = tables->unit_tables.enemy_dynamic.x[idx] - x;
        const float dy = tables->unit_tables.enemy_dynamic.y[idx] - y;
        if (dx * dx + dy * dy > reach2) continue;
        candidates[count++] = idx;
    }
    if (count == 0) return target_idx;
    return candidates[rng_below(RNG_BATTLE, count)];
}

_Bool archer_reach_ready(unsigned int present, unsigned int shooting, float center_distance2, float range, _Bool *decided) {
    static int cached = -1;
    *decided = flag_on("archer_reach", &cached);
    if (!*decided || present == 0) return false;
    const float close = range * CLOSE_FRACTION;
    if (center_distance2 <= close * close) return true;
    return (float)shooting >= (float)present * REACH_SHARE;
}

void archer_lead(const Table *tables, unsigned int target_idx, unsigned int battalion_size, float *vec_x, float *vec_y) {
    static int cached = -1;
    if (!flag_on("arrow_lead", &cached) || battalion_size == 0) return;
    const unsigned int b = target_idx / battalion_size;
    *vec_x = tables->general_tables.enemy_dynamic.vec_x[b];
    *vec_y = tables->general_tables.enemy_dynamic.vec_y[b];
}
