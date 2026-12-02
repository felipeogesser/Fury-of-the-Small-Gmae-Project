#include "cavalry_impact.h"
#include "ai_order_internal.h"
#include "battalion_table_internal.h"
#include "battalion_types.h"
#include "battle_step.h"
#include "shared_memory_orders.h"
#include "table_internal.h"
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define SIDES 2
#define MAX_SQUAD 64
#define MAX_UNITS (MAX_BATTALIONS * MAX_SQUAD)
#define COOLDOWN 1.5f
#define CRAWL_DECAY 0.9f
#define KNOCK_REACH 30.0f
#define KNOCK_SHARE 0.8f
#define KNOCK_DECAY 0.8f
#define KNOCK_MAX 7.0f
#define KNOCK_MIN_SPEED 1.0f
#define KNOCK_MIN_SHARE 0.5f
#define SPEAR_RESIST 0.35f
#define LARGE_RESIST 0.5f
#define NEAR_BATTALION 400.0f

typedef struct ImpactSide {
    const float *owner;
    float timer[MAX_BATTALIONS];
    _Bool spent[MAX_BATTALIONS];
    enum OrderType type[MAX_BATTALIONS];
    enum BattalionMovementPace pace[MAX_BATTALIONS];
    unsigned int target[MAX_BATTALIONS];
    float dest_x[MAX_BATTALIONS];
    float dest_y[MAX_BATTALIONS];
    float knock_x[MAX_UNITS];
    float knock_y[MAX_UNITS];
} ImpactSide;

static ImpactSide sides[SIDES];

static int impact_enabled(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        cached = !(off && strstr(off, "cavalry_impact"));
    }
    return cached;
}

void cavalry_impact_reset(void) {
    memset(sides, 0, sizeof(sides));
}

static ImpactSide *side_of(const float *units) {
    for (unsigned int s = 0; s < SIDES; s++) {
        if (sides[s].owner == units) return &sides[s];
        if (sides[s].owner == NULL) {
            sides[s].owner = units;
            return &sides[s];
        }
    }
    return NULL;
}

static ImpactSide *own_side(const Table *tables) {
    return side_of(tables->unit_tables.friendly_dynamic.x);
}

static _Bool is_rider(const Table *tables, unsigned int b) {
    return tables->battalion_tables.friendly_static.battalion_type[b] == CAVALRY && !tables->battalion_tables.friendly_static.is_ranged[b];
}

static _Bool in_cooldown(const ImpactSide *side, unsigned int b) {
    return side != NULL && b < MAX_BATTALIONS && side->timer[b] > 0.0f;
}

_Bool cavalry_impact_holds_fire(const Table *tables, unsigned int b) {
    if (!impact_enabled()) return false;
    return in_cooldown(own_side(tables), b);
}

_Bool cavalry_impact_has_landed(const Table *tables, unsigned int b) {
    if (!impact_enabled() || b >= MAX_BATTALIONS) return false;
    const ImpactSide *side = own_side(tables);
    return side != NULL && side->spent[b] && side->timer[b] <= 0.0f;
}

void cavalry_impact_hold_orders(Table *tables, unsigned int battalion_count) {
    if (!impact_enabled()) return;
    ImpactSide *side = own_side(tables);
    if (side == NULL) return;
    BattalionOrderTable *order = &tables->battalion_order;
    for (unsigned int b = 0; b < battalion_count && b < MAX_BATTALIONS; b++) {
        if (!in_cooldown(side, b)) continue;
        order->type[b] = side->type[b];
        order->pace[b] = side->pace[b];
        order->target[b] = side->target[b];
        order->dest_x[b] = side->dest_x[b];
        order->dest_y[b] = side->dest_y[b];
    }
}

void cavalry_impact_crawl(Table *tables, unsigned int battalion_count, unsigned int battalion_size) {
    if (!impact_enabled() || battalion_size > MAX_SQUAD) return;
    ImpactSide *side = own_side(tables);
    if (side == NULL) return;
    UnitDynamicTable *units = &tables->unit_tables.friendly_dynamic;
    for (unsigned int b = 0; b < battalion_count && b < MAX_BATTALIONS; b++) {
        if (!in_cooldown(side, b)) continue;
        for (unsigned int k = 0; k < battalion_size; k++) {
            const unsigned int i = b * battalion_size + k;
            if (!units->is_present[i]) continue;
            units->vec_x[i] = units->last_step_x[i] * CRAWL_DECAY;
            units->vec_y[i] = units->last_step_y[i] * CRAWL_DECAY;
        }
    }
}

static _Bool has_contact(const Table *tables, unsigned int b, unsigned int battalion_size) {
    for (unsigned int k = 0; k < battalion_size; k++) {
        const unsigned int i = b * battalion_size + k;
        if (tables->unit_tables.friendly_dynamic.is_present[i] && tables->unit_tables.friendly_dynamic.contact_idx[i] != -1U) return true;
    }
    return false;
}

static void start_cooldowns(Table *tables, ImpactSide *side, unsigned int battalion_count, unsigned int battalion_size) {
    const BattalionOrderTable *order = &tables->battalion_order;
    for (unsigned int b = 0; b < battalion_count && b < MAX_BATTALIONS; b++) {
        if (side->timer[b] > 0.0f) side->timer[b] = fmaxf(side->timer[b] - BATTLE_TICK_DT, 0.0f);
        const _Bool charging = tables->battalion_tables.friendly_dynamic.movement_state[b] == CHARGING;
        if (!charging) side->spent[b] = false;
        if (!tables->battalion_tables.friendly_dynamic.is_present[b] || !is_rider(tables, b)) {
            side->timer[b] = 0.0f;
            continue;
        }
        if (!charging || side->spent[b] || side->timer[b] > 0.0f || !has_contact(tables, b, battalion_size)) continue;
        side->spent[b] = true;
        side->timer[b] = COOLDOWN;
        side->type[b] = order->type[b];
        side->pace[b] = order->pace[b];
        side->target[b] = order->target[b];
        side->dest_x[b] = order->dest_x[b];
        side->dest_y[b] = order->dest_y[b];
    }
}

static float resistance(const Table *tables, unsigned int eb) {
    if (tables->battalion_tables.enemy_static.is_anti_large[eb]) return SPEAR_RESIST;
    if (tables->battalion_tables.enemy_static.is_large[eb]) return LARGE_RESIST;
    return 1.0f;
}

static void knock(float *kx, float *ky, float ix, float iy) {
    *kx += ix;
    *ky += iy;
    const float len = sqrtf(*kx * *kx + *ky * *ky);
    if (len > KNOCK_MAX) {
        *kx *= KNOCK_MAX / len;
        *ky *= KNOCK_MAX / len;
    }
}

static void push_enemies(Table *tables, const ImpactSide *side, ImpactSide *foe, unsigned int battalion_count, unsigned int battalion_size) {
    const UnitDynamicTable *units = &tables->unit_tables.friendly_dynamic;
    const UnitDynamicTable *enemy = &tables->unit_tables.enemy_dynamic;
    const float reach2 = KNOCK_REACH * KNOCK_REACH;
    for (unsigned int b = 0; b < battalion_count; b++) {
        if (!tables->battalion_tables.friendly_dynamic.is_present[b] || !is_rider(tables, b)) continue;
        if (tables->battalion_tables.friendly_dynamic.movement_state[b] != CHARGING && !in_cooldown(side, b)) continue;
        for (unsigned int eb = 0; eb < battalion_count; eb++) {
            const float bdx = tables->battalion_tables.enemy_dynamic.x[eb] - tables->battalion_tables.friendly_dynamic.x[b];
            const float bdy = tables->battalion_tables.enemy_dynamic.y[eb] - tables->battalion_tables.friendly_dynamic.y[b];
            if (bdx * bdx + bdy * bdy > NEAR_BATTALION * NEAR_BATTALION) continue;
            const float resist = resistance(tables, eb);
            for (unsigned int k = 0; k < battalion_size; k++) {
                const unsigned int i = b * battalion_size + k;
                if (!units->is_present[i]) continue;
                const float mx = units->last_step_x[i];
                const float my = units->last_step_y[i];
                const float speed = sqrtf(mx * mx + my * my);
                if (speed < KNOCK_MIN_SPEED || speed < tables->battalion_tables.friendly_dynamic.speed[b] * KNOCK_MIN_SHARE) continue;
                for (unsigned int m = 0; m < battalion_size; m++) {
                    const unsigned int j = eb * battalion_size + m;
                    if (!enemy->is_present[j] && (!enemy->is_dead[j] || enemy->alpha[j] <= 0.0f)) continue;
                    const float dx = enemy->x[j] - units->x[i];
                    const float dy = enemy->y[j] - units->y[i];
                    const float d2 = dx * dx + dy * dy;
                    if (d2 >= reach2 || d2 < 1e-6f) continue;
                    const float d = sqrtf(d2);
                    const float rx = dx / d, ry = dy / d;
                    const float into = (mx * rx + my * ry) / speed;
                    if (into <= 0.0f) continue;
                    float ux = 0.5f * mx / speed + 0.5f * rx;
                    float uy = 0.5f * my / speed + 0.5f * ry;
                    const float ul = sqrtf(ux * ux + uy * uy);
                    if (ul < 1e-6f) continue;
                    const float strength = speed * KNOCK_SHARE * resist * into;
                    knock(&foe->knock_x[j], &foe->knock_y[j], ux / ul * strength, uy / ul * strength);
                }
            }
        }
    }
}

static void slide(Table *tables, ImpactSide *side, unsigned int battalion_count, unsigned int battalion_size) {
    UnitDynamicTable *units = &tables->unit_tables.friendly_dynamic;
    const unsigned int unit_count = battalion_count * battalion_size;
    for (unsigned int i = 0; i < unit_count; i++) {
        float *kx = &side->knock_x[i];
        float *ky = &side->knock_y[i];
        if (fabsf(*kx) + fabsf(*ky) < 0.01f) continue;
        if (units->is_present[i] || (units->is_dead[i] && units->alpha[i] > 0.0f)) {
            units->x[i] += *kx;
            units->y[i] += *ky;
        }
        *kx *= KNOCK_DECAY;
        *ky *= KNOCK_DECAY;
    }
}

void cavalry_impact_step(Table *tables, unsigned int battalion_count, unsigned int battalion_size) {
    if (!impact_enabled() || battalion_size > MAX_SQUAD || battalion_count > MAX_BATTALIONS) return;
    ImpactSide *side = own_side(tables);
    ImpactSide *foe = side_of(tables->unit_tables.enemy_dynamic.x);
    if (side == NULL || foe == NULL) return;
    start_cooldowns(tables, side, battalion_count, battalion_size);
    push_enemies(tables, side, foe, battalion_count, battalion_size);
    slide(tables, side, battalion_count, battalion_size);
}
