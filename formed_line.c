#include "formed_line.h"
#include "ai_order_internal.h"
#include "battalion_table_internal.h"
#include "battalion_types.h"
#include "shared_memory_orders.h"
#include "table_internal.h"
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define FORM_TIME 4.0f
#define STRAY_GAP 450.0f
#define FORM_ATTACK 4.0f
#define FORM_DEFENSE 6.0f
#define SIDES 2

static const _Bool *owners[SIDES];
static float timers[SIDES][MAX_BATTALIONS];

static int formed_line_enabled(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        cached = !(off && strstr(off, "formed_line"));
    }
    return cached;
}

void formed_line_reset(void) {
    memset(owners, 0, sizeof(owners));
    memset(timers, 0, sizeof(timers));
}

static float *timer_of(const Table *tables, unsigned int i) {
    const _Bool *key = tables->battalion_tables.friendly_dynamic.is_bracing;
    for (unsigned int side = 0; side < SIDES; side++) {
        if (owners[side] == key) return &timers[side][i];
        if (owners[side] == NULL) {
            owners[side] = key;
            return &timers[side][i];
        }
    }
    return NULL;
}

static _Bool is_redeploying(const Table *tables, unsigned int i) {
    if (tables->battalion_tables.friendly_dynamic.lifecycle_state[i] != NORMAL) return true;
    if (!tables->battalion_tables.friendly_dynamic.is_controllable[i]) return true;
    return tables->battalion_order.type[i] == ORDER_MOVE && tables->battalion_order.pace[i] == PACE_RUN;
}

static _Bool is_keeping_formation(const Table *tables, unsigned int i) {
    const enum OrderType type = tables->battalion_order.type[i];
    if (type == ORDER_HOLD) return true;
    if (type != ORDER_MOVE) return false;
    const float dx = tables->battalion_order.dest_x[i] - tables->battalion_tables.friendly_dynamic.x[i];
    const float dy = tables->battalion_order.dest_y[i] - tables->battalion_tables.friendly_dynamic.y[i];
    return sqrtf(dx * dx + dy * dy) <= STRAY_GAP;
}

void formed_line_update(Table *tables, unsigned int i, float dt) {
    _Bool *is_bracing = &tables->battalion_tables.friendly_dynamic.is_bracing[i];
    float *timer = (i < MAX_BATTALIONS) ? timer_of(tables, i) : NULL;
    if (!formed_line_enabled() || timer == NULL) {
        *is_bracing = false;
        return;
    }
    if (is_redeploying(tables, i)) *timer = 0.0f;
    else if (is_keeping_formation(tables, i)) *timer = fminf(*timer + dt, FORM_TIME);
    *is_bracing = *timer >= FORM_TIME;
    if (!*is_bracing) return;
    tables->battalion_tables.friendly_dynamic.meele_attack[i] += FORM_ATTACK;
    tables->battalion_tables.friendly_dynamic.meele_defense[i] += FORM_DEFENSE;
}
