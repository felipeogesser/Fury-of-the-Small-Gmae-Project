#include "charge_momentum.h"
#include "battalion_types.h"
#include "shared_memory_orders.h"
#include "table_internal.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define SIDES 2
#define BUILDUP 1.0f
#define LOSS_RATE 3.0f
#define RUN_SHARE 0.6f
#define MIN_STEP 0.5f

typedef struct MomentumSide {
    const float *owner;
    float momentum[MAX_BATTALIONS];
} MomentumSide;

static MomentumSide sides[SIDES];

static int momentum_enabled(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        cached = !(off && strstr(off, "charge_momentum"));
    }
    return cached;
}

void charge_momentum_reset(void) {
    memset(sides, 0, sizeof(sides));
}

static MomentumSide *own_side(const Table *tables) {
    const float *units = tables->unit_tables.friendly_dynamic.x;
    for (unsigned int s = 0; s < SIDES; s++) {
        if (sides[s].owner == units) return &sides[s];
        if (sides[s].owner == NULL) {
            sides[s].owner = units;
            return &sides[s];
        }
    }
    return NULL;
}

static float mean_step(const Table *tables, unsigned int b, unsigned int battalion_size) {
    const UnitDynamicTable *units = &tables->unit_tables.friendly_dynamic;
    float total = 0.0f;
    unsigned int count = 0;
    for (unsigned int k = 0; k < battalion_size; k++) {
        const unsigned int i = b * battalion_size + k;
        if (!units->is_present[i]) continue;
        total += sqrtf(units->last_step_x[i] * units->last_step_x[i] + units->last_step_y[i] * units->last_step_y[i]);
        count++;
    }
    return count ? total / (float)count : 0.0f;
}

void charge_momentum_track(const Table *tables, unsigned int b, unsigned int battalion_size, float dt) {
    if (!momentum_enabled() || b >= MAX_BATTALIONS) return;
    MomentumSide *side = own_side(tables);
    if (side == NULL) return;
    float *m = &side->momentum[b];
    const float speed = tables->battalion_tables.friendly_dynamic.speed[b];
    const float step = mean_step(tables, b, battalion_size);
    const _Bool moving = step >= MIN_STEP && step >= speed * RUN_SHARE;
    const _Bool charging = tables->battalion_tables.friendly_dynamic.movement_state[b] == CHARGING;
    if (charging) *m = 0.0f;
    else if (moving) *m = fminf(*m + dt, BUILDUP);
    else *m = fmaxf(*m - dt * LOSS_RATE, 0.0f);
}

_Bool charge_momentum_ready(const Table *tables, unsigned int b) {
    if (!momentum_enabled() || b >= MAX_BATTALIONS) return true;
    MomentumSide *side = own_side(tables);
    if (side == NULL) return true;
    return side->momentum[b] >= BUILDUP;
}
