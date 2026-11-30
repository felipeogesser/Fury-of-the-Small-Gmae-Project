#include "steady_facing.h"
#include "ai_order_internal.h"
#include "battalion_table_internal.h"
#include "battalion_types.h"
#include "table_internal.h"
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define SHUFFLE_GAP 300.0f
#define TURN_COS 0.7f

static int steady_facing_enabled(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        cached = !(off && strstr(off, "steady_facing"));
    }
    return cached;
}

_Bool steady_facing_keeps(const Table *tables, unsigned int b, float general_x, float general_y, float forward_x, float forward_y, float vec_x, float vec_y) {
    if (!steady_facing_enabled()) return false;
    if (tables->battalion_tables.friendly_static.battalion_type[b] == CAVALRY) return false;
    if (tables->battalion_order.type[b] != ORDER_MOVE) return false;
    const float dx = tables->battalion_order.dest_x[b] - general_x;
    const float dy = tables->battalion_order.dest_y[b] - general_y;
    if (dx * dx + dy * dy > SHUFFLE_GAP * SHUFFLE_GAP) return false;
    const float step = sqrtf(vec_x * vec_x + vec_y * vec_y);
    if (step < 1e-6f) return false;
    return (vec_x * forward_x + vec_y * forward_y) / step < TURN_COS;
}
