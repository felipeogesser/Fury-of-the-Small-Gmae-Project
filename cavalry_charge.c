#include "cavalry_charge.h"
#include "battalion_types.h"
#include "formation.h"
#include "table_internal.h"
#include <math.h>
#include <stdbool.h>

#define CHARGE_REACH 0.8f
#define CHARGE_SEPARATION 0.6f

static _Bool has_contact(const Table *tables, unsigned int b, unsigned int battalion_size) {
    for (unsigned int k = 0; k < battalion_size; k++) {
        const unsigned int idx = b * battalion_size + k;
        if (!tables->unit_tables.friendly_dynamic.is_present[idx]) continue;
        if (tables->unit_tables.friendly_dynamic.is_engaged[idx] && tables->unit_tables.friendly_dynamic.is_target_in_range[idx]) return true;
    }
    return false;
}

_Bool is_cavalry_collapsed(const Table *tables, unsigned int b, unsigned int battalion_size) {
    if (tables->battalion_tables.friendly_dynamic.is_headless[b]) return false;
    if (tables->battalion_tables.friendly_static.battalion_type[b] != CAVALRY) return false;
    if (tables->battalion_order.type[b] != ORDER_ATTACK) return false;
    const enum BattalionMovementMode state = tables->battalion_tables.friendly_dynamic.movement_state[b];
    if (state == CHARGING || state == FIGHTING) return true;
    return has_contact(tables, b, battalion_size);
}

static _Bool own_target(const Table *tables, unsigned int idx, unsigned int target_b, unsigned int battalion_size, float *x, float *y) {
    if (!tables->unit_tables.friendly_dynamic.is_engaged[idx]) return false;
    const unsigned int t = tables->unit_tables.friendly_dynamic.target_idx[idx];
    const enum TargetType type = tables->unit_tables.friendly_dynamic.target_type[idx];
    const unsigned int owner = (type == TARGET_UNIT) ? t / battalion_size : t;
    const _Bool target_alive = tables->battalion_tables.enemy_dynamic.is_present[target_b];
    if (owner != target_b && target_alive && !tables->unit_tables.friendly_dynamic.is_target_in_range[idx]) return false;
    if (type == TARGET_UNIT && tables->unit_tables.enemy_dynamic.is_present[t] && tables->unit_tables.enemy_dynamic.hp[t] > 0.0f) {
        *x = tables->unit_tables.enemy_dynamic.x[t];
        *y = tables->unit_tables.enemy_dynamic.y[t];
        return true;
    }
    if (type == TARGET_GENERAL && tables->general_tables.enemy_dynamic.is_present[t] && tables->general_tables.enemy_dynamic.hp[t] > 0.0f) {
        *x = tables->general_tables.enemy_dynamic.x[t];
        *y = tables->general_tables.enemy_dynamic.y[t];
        return true;
    }
    return false;
}

static _Bool nearest_in_battalion(const Table *tables, unsigned int target_b, unsigned int battalion_size,
                        float fx, float fy, float *x, float *y) {
    float best = INFINITY;
    for (unsigned int k = 0; k < battalion_size; k++) {
        const unsigned int e = target_b * battalion_size + k;
        if (!tables->unit_tables.enemy_dynamic.is_present[e] || tables->unit_tables.enemy_dynamic.hp[e] <= 0.0f) continue;
        const float dx = tables->unit_tables.enemy_dynamic.x[e] - fx;
        const float dy = tables->unit_tables.enemy_dynamic.y[e] - fy;
        const float d = dx * dx + dy * dy;
        if (d < best) {
            best = d;
            *x = tables->unit_tables.enemy_dynamic.x[e];
            *y = tables->unit_tables.enemy_dynamic.y[e];
        }
    }
    if (tables->general_tables.enemy_dynamic.is_present[target_b] && tables->general_tables.enemy_dynamic.hp[target_b] > 0.0f) {
        const float dx = tables->general_tables.enemy_dynamic.x[target_b] - fx;
        const float dy = tables->general_tables.enemy_dynamic.y[target_b] - fy;
        const float d = dx * dx + dy * dy;
        if (d < best) {
            best = d;
            *x = tables->general_tables.enemy_dynamic.x[target_b];
            *y = tables->general_tables.enemy_dynamic.y[target_b];
        }
    }
    return best < INFINITY;
}

static void seek(float x, float y, float tx, float ty, float reach, float max_step, float *vx, float *vy) {
    const float dx = tx - x;
    const float dy = ty - y;
    const float len = sqrtf(dx * dx + dy * dy);
    if (len <= reach) return;
    const float step = fminf(len - reach, max_step);
    *vx += dx / len * step;
    *vy += dy / len * step;
}

static void separate(const Table *tables, unsigned int self, unsigned int b, unsigned int battalion_size,
                unsigned int unit_count, float radius, float *vx, float *vy) {
    const float *ux = tables->unit_tables.friendly_dynamic.x;
    const float *uy = tables->unit_tables.friendly_dynamic.y;
    for (unsigned int k = 0; k < battalion_size; k++) {
        const unsigned int o = b * battalion_size + k;
        if (o >= unit_count || o == self || !tables->unit_tables.friendly_dynamic.is_present[o]) continue;
        const float dx = ux[self] - ux[o];
        const float dy = uy[self] - uy[o];
        const float d2 = dx * dx + dy * dy;
        if (d2 >= radius * radius || d2 < 1e-6f) continue;
        const float d = sqrtf(d2);
        const float push = (radius - d) * CHARGE_SEPARATION;
        *vx += dx / d * push;
        *vy += dy / d * push;
    }
}

void steer_collapsed_cavalry(Table *tables, const unsigned int battalion_count,
                        const unsigned int unit_count, const unsigned int battalion_size,
                        const float unit_w, const float unit_h, const float catch_up) {
    const float radius = unit_w < unit_h ? unit_w : unit_h;
    for (unsigned int b = 0; b < battalion_count; b++) {
        if (!tables->battalion_tables.friendly_dynamic.is_present[b]) continue;
        if (!is_cavalry_collapsed(tables, b, battalion_size)) continue;
        const float max_step = tables->battalion_tables.friendly_dynamic.speed[b] * catch_up;
        const float reach = tables->battalion_tables.friendly_static.range[b] * CHARGE_REACH;
        const unsigned int target_b = tables->battalion_tables.friendly_dynamic.target_battalion_idx[b];
        for (unsigned int k = 0; k < battalion_size; k++) {
            const unsigned int idx = b * battalion_size + k;
            if (idx >= unit_count) break;
            if (!tables->unit_tables.friendly_dynamic.is_present[idx]) continue;
            const float x = tables->unit_tables.friendly_dynamic.x[idx];
            const float y = tables->unit_tables.friendly_dynamic.y[idx];
            float tx = 0.0f, ty = 0.0f;
            float *vx = &tables->unit_tables.friendly_dynamic.vec_x[idx];
            float *vy = &tables->unit_tables.friendly_dynamic.vec_y[idx];
            if (target_b < battalion_count && (own_target(tables, idx, target_b, battalion_size, &tx, &ty) || nearest_in_battalion(tables, target_b, battalion_size, x, y, &tx, &ty))) {
                seek(x, y, tx, ty, reach, max_step, vx, vy);
            } else if (tables->general_tables.friendly_dynamic.is_present[b]) {
                seek(x, y, tables->general_tables.friendly_dynamic.x[b], tables->general_tables.friendly_dynamic.y[b],
                     radius * 2.0f, max_step, vx, vy);
            }
            separate(tables, idx, b, battalion_size, unit_count, radius, vx, vy);
        }
    }
}
