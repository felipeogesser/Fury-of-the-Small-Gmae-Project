#include "archer_power.h"
#include <stdlib.h>
#include <string.h>

#define DAMAGE_SCALE 2.0f
#define RELOAD_SCALE 0.65f
#define SPEED_SCALE 1.5f
#define SCATTER_SCALE 0.6f

static int archer_power_enabled(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        cached = !(off && strstr(off, "archer_power"));
    }
    return cached;
}

float archer_arrow_damage(float strength) {
    return archer_power_enabled() ? strength * DAMAGE_SCALE : strength;
}

float archer_reload(float attack_speed) {
    return archer_power_enabled() ? attack_speed * RELOAD_SCALE : attack_speed;
}

static int arrow_flight_enabled(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *off = getenv("CGAME_FEATURES_OFF");
        cached = !(off && strstr(off, "arrow_flight"));
    }
    return cached;
}

float archer_arrow_speed(float speed) {
    return arrow_flight_enabled() ? speed * SPEED_SCALE : speed;
}

float archer_arrow_scatter(float scatter) {
    return arrow_flight_enabled() ? scatter * SCATTER_SCALE : scatter;
}
