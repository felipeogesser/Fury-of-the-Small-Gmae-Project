#include "friend_steering.h"
#include "battalion_types.h"
#include "table_internal.h"
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define LOOKAHEAD 140.0f
#define HEADING_COS 0.35f
#define MAX_TURN 1.1f
#define MIN_SPEED 0.05f

static int steering_enabled(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        cached = !(off && strstr(off, "friend_steering"));
    }
    return cached;
}

static _Bool battalion_disc(const Table *tables, unsigned int b, unsigned int battalion_size,
                            float *cx, float *cy, float *radius, float *vx, float *vy) {
    const float *x = tables->unit_tables.friendly_dynamic.x;
    const float *y = tables->unit_tables.friendly_dynamic.y;
    const float *vec_x = tables->unit_tables.friendly_dynamic.vec_x;
    const float *vec_y = tables->unit_tables.friendly_dynamic.vec_y;
    const _Bool *present = tables->unit_tables.friendly_dynamic.is_present;
    float sx = 0.0f, sy = 0.0f, svx = 0.0f, svy = 0.0f;
    unsigned int n = 0;
    for (unsigned int k = 0; k < battalion_size; k++) {
        const unsigned int u = b * battalion_size + k;
        if (!present[u]) continue;
        sx += x[u]; sy += y[u]; svx += vec_x[u]; svy += vec_y[u];
        n++;
    }
    if (n == 0) return false;
    *cx = sx / n; *cy = sy / n; *vx = svx / n; *vy = svy / n;
    float far = 0.0f;
    for (unsigned int k = 0; k < battalion_size; k++) {
        const unsigned int u = b * battalion_size + k;
        if (!present[u]) continue;
        const float d = hypotf(x[u] - *cx, y[u] - *cy);
        if (d > far) far = d;
    }
    *radius = far;
    return true;
}

void steer_around_friends(Table *tables, const unsigned int battalion_count, const unsigned int battalion_size) {
    if (!steering_enabled() || battalion_count == 0) return;
    float cx[battalion_count], cy[battalion_count], radius[battalion_count], vx[battalion_count], vy[battalion_count];
    _Bool alive[battalion_count];
    for (unsigned int b = 0; b < battalion_count; b++) {
        alive[b] = tables->battalion_tables.friendly_dynamic.is_present[b] &&
                   battalion_disc(tables, b, battalion_size, &cx[b], &cy[b], &radius[b], &vx[b], &vy[b]);
    }
    for (unsigned int b = 0; b < battalion_count; b++) {
        if (!alive[b]) continue;
        if (tables->battalion_tables.friendly_dynamic.movement_state[b] == FIGHTING) continue;
        const float speed = hypotf(vx[b], vy[b]);
        if (speed < MIN_SPEED) continue;
        const float hx = vx[b] / speed, hy = vy[b] / speed;
        float turn = 0.0f;
        for (unsigned int o = 0; o < battalion_count; o++) {
            if (o == b || !alive[o]) continue;
            const float dx = cx[o] - cx[b], dy = cy[o] - cy[b];
            const float d = hypotf(dx, dy);
            if (d < 1e-3f) continue;
            const float reach = radius[b] + radius[o] + LOOKAHEAD;
            if (d > reach) continue;
            const float heading = (dx * hx + dy * hy) / d;
            if (heading < HEADING_COS) continue;
            const float ox = vx[o], oy = vy[o];
            if (ox * hx + oy * hy > 0.8f * speed) continue;
            const float closeness = (reach - d) / LOOKAHEAD;
            const float cross = hx * dy - hy * dx;
            const float side = (cross > 0.0f) ? -1.0f : 1.0f;
            const float weight = fminf(closeness, 1.0f) * heading;
            if (fabsf(side * weight) > fabsf(turn)) turn = side * weight;
        }
        if (turn == 0.0f) continue;
        const float angle = fmaxf(-MAX_TURN, fminf(MAX_TURN, turn * MAX_TURN));
        const float c = cosf(angle), s = sinf(angle);
        for (unsigned int k = 0; k < battalion_size; k++) {
            const unsigned int u = b * battalion_size + k;
            if (!tables->unit_tables.friendly_dynamic.is_present[u]) continue;
            float *ux = &tables->unit_tables.friendly_dynamic.vec_x[u];
            float *uy = &tables->unit_tables.friendly_dynamic.vec_y[u];
            const float rx = *ux * c - *uy * s;
            const float ry = *ux * s + *uy * c;
            *ux = rx;
            *uy = ry;
        }
    }
}
