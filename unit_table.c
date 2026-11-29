#include "unit_table.h"
#include "cavalry_impact.h"
#include "archer_power.h"
#include "archer_aim.h"
#include "unit_facing.h"
#include "audio.h"
#include "unit_table_internal.h"
#include "unit_types.h"
#include "animation.h"
#include "animation_types.h"
#include "aos_soa_transformer.h"
#include "battlefield_types.h"
#include "camera.h"
#include "collision.h"
#include "combat.h"
#include "direction_types.h"
#include "engine_internal.h"
#include "field_entry.h"
#include "flank.h"
#include "formation.h"
#include "cavalry_charge.h"
#include "friend_steering.h"
#include "maps_internal.h"
#include "memory_arena.h"
#include "projectile.h"
#include "projectile_internal.h"
#include "spreadsheet.h"
#include "spreadsheet_internal.h"
#include "sprites_internal.h"
#include "steering.h"
#include "table_internal.h"
#include "shared_memory_orders.h"
#include <stdlib.h>
#include <stddef.h>
#include <math.h>
#include <stdio.h>
#include <stdbool.h>
#include <limits.h>

#define PUSH_CHARGE_EQUAL 0.15f
#define PUSH_LARGE 0.25f
#define PUSH_LARGE_CHARGING 0.85f
#define RANGE_HYSTERESIS 1.25f
#define ENGAGED_APPROACH 0.6f
#define ENGAGED_STOP_FRACTION 0.9f
#define BATTALION_REACH 900.0f
#define MEELE_SEARCH_RANGE 200.0f
#define ENGAGE_WAIT 1.0f
#define SEARCH_INTERVAL 4u
#define MELEE_DAMAGE_MULTIPLIER 4.0f
#define ARCHER_MELEE_RANGE 35.0f // an enemy this close gets a melee blow instead of an arrow
#define MAX_FLANK_HIT_CHANCE 95.0f
#define GENERAL_SCREEN 60.0f
#define ARCHER_MELEE_HOLD 1.5f
#define ARCHER_MELEE_SWING 1.0f  // seconds between an archer's melee blows; attack_speed is its reload

#define DISTANCE 36.0f // DISTANCE_BETWEEN_GENERAL_AND_BATTALION_CENTROID
#define UNIT_WIDTH 24.0f
#define UNIT_HEIGHT 24.0f
#define PADDING_X 8.0f
#define PADDING_Y 4.0f
#define CATCH_UP 1.5f // a unit moves at most battalion speed * CATCH_UP per tick, so it can catch up with its slot
#define MIN_DIST 26.0f
#define ENEMY_MIN_DIST 26.0f
#define PASSES 3
#define ENEMY_PASSES 2

// private prototypes
static void unit_dynamic_table_init(
    Unit *unit,
    UnitDynamicTable *mock_dynamic_table,
    const ComplexFieldEntry *unit_field_table_ptr,
    const ComplexFieldEntry *mock_dynamic_field_table,
    enum Direction dir,
    unsigned int unit_count);
static void allocate_mock_soa_memory(
    unsigned int obj_count,
    UnitDynamicTable *mock_friendly_dynamic_table,
    UnitDynamicTable *mock_enemy_dynamic_table);
static void allocate_mem_for_mock(unsigned int obj_count, const ComplexFieldEntry *field_table, void *mock);
static void resolve_attack(Table *tables, unsigned int battalion_count, unsigned int battalion_size, enum ArmyBattlefieldSide side, float dt);
static _Bool aim_ranged_attack(Table *tables, unsigned int i, unsigned int battalion_count, unsigned int battalion_size, _Bool holds_fire);
static void fire_arrow(Table *tables, unsigned int i, unsigned int battalion_size, enum ArmyBattlefieldSide side, float dt);
static unsigned int nearest_unit_of_battalion(float fx, float fy, const Table *tables, unsigned int battalion_size, unsigned int battalion_idx);
static void update_position(Table *tables, const Map *map, unsigned int battalion_count, unsigned int battalion_size, unsigned int unit_count, enum ArmyBattlefieldSide side);
static void apply_map_bounds(Table *tables, const Map *map, unsigned int unit_count, unsigned int battalion_size, float unit_w, float unit_h);
static void keep_inside_map(float *x, float *y, const Map *map, float w, float h);
static void update_direction(Table *tables, unsigned int unit_count);
static void animation_table_update(Table *tables, unsigned int unit_count, unsigned int battalion_size);
static _Bool try_engage_enemy(float fx, float fy, float search_range, enum TargetType *target_type, unsigned int *target_idx, Table *tables, unsigned int battalion_count, unsigned int battalion_size, unsigned int engaged_battalion_idx, unsigned int preferred_battalion_idx);
static _Bool is_enemy_in_range(float fx, float fy, float range, float tx, float ty);
static void get_close_to_engaged_target(Table *tables, unsigned int unit_count, unsigned int battalion_size, float catch_up);
static void routing_units(Table *tables, unsigned int unit_count, unsigned int battalion_size, enum ArmyBattlefieldSide side);
static void move_units_by_vec(Table *tables, unsigned int unit_count, unsigned int battalion_size, float catch_up);
static void update_alpha(Table *tables, unsigned int unit_count, unsigned int battalion_size, float dt);
//static float wrap_direction(float dir);
static void search_enemy_battalion(float fx, float fy, const Table *tables, unsigned int battalion_size, unsigned int battalion_idx, float *best_dist, enum TargetType *best_type, unsigned int *best_idx);
static float push_power(const UnitDynamicTable *units, const BattalionStaticTable *battalion_static, const BattalionDynamicTable *battalion_dynamic, unsigned int i, unsigned int battalion_size, _Bool against_large);
static void resolve_collisions_with_enemy(Table *tables, unsigned int battalion_count, unsigned int battalion_size, float min_dist, unsigned int passes);
static void update_enemy_boxes(const Table *tables, unsigned int battalion_count, unsigned int battalion_size);
static float box_distance2(unsigned int b, float x, float y);

static void *unit_table_start_address_alloc = NULL;
static float enemy_box[MAX_BATTALIONS][4];
static _Bool enemy_box_valid[MAX_BATTALIONS];

static const ComplexFieldEntry unit_dynamic_table_field_table[] = {

    #define OFFSET_OF(type, member) offsetof(type, member)
    #define ELEMENT_SIZE_OF(type, member) (sizeof(*(((type *)0)->member)))

    { "direction",      OFFSET_OF(UnitDynamicTable, direction),      ELEMENT_SIZE_OF(UnitDynamicTable, direction),      S_INT,       NULL },
    { "target_idx",     OFFSET_OF(UnitDynamicTable, target_idx),     ELEMENT_SIZE_OF(UnitDynamicTable, target_idx),     U_INT,       NULL },
    { "target_type",    OFFSET_OF(UnitDynamicTable, target_type),    ELEMENT_SIZE_OF(UnitDynamicTable, target_type),    S_INT,       NULL },
    { "vec_x",          OFFSET_OF(UnitDynamicTable, vec_x),          ELEMENT_SIZE_OF(UnitDynamicTable, vec_x),          FLOAT,       NULL },
    { "vec_y",          OFFSET_OF(UnitDynamicTable, vec_y),          ELEMENT_SIZE_OF(UnitDynamicTable, vec_y),          FLOAT,       NULL },
    { "x",              OFFSET_OF(UnitDynamicTable, x),              ELEMENT_SIZE_OF(UnitDynamicTable, x),              FLOAT,       NULL },
    { "y",              OFFSET_OF(UnitDynamicTable, y),              ELEMENT_SIZE_OF(UnitDynamicTable, y),              FLOAT,       NULL },
    { "hp",             OFFSET_OF(UnitDynamicTable, hp),             ELEMENT_SIZE_OF(UnitDynamicTable, hp),             FLOAT,       NULL },
    { "attack_timer",             OFFSET_OF(UnitDynamicTable, attack_timer),             ELEMENT_SIZE_OF(UnitDynamicTable, attack_timer),             FLOAT,       NULL },
    { "alpha",   OFFSET_OF(UnitDynamicTable, alpha),   ELEMENT_SIZE_OF(UnitDynamicTable, alpha),   FLOAT, NULL },
    { "last_step_x",    OFFSET_OF(UnitDynamicTable, last_step_x),    ELEMENT_SIZE_OF(UnitDynamicTable, last_step_x),    FLOAT,       NULL },
    { "last_step_y",    OFFSET_OF(UnitDynamicTable, last_step_y),    ELEMENT_SIZE_OF(UnitDynamicTable, last_step_y),    FLOAT,       NULL },
    { "engage_wait",    OFFSET_OF(UnitDynamicTable, engage_wait),    ELEMENT_SIZE_OF(UnitDynamicTable, engage_wait),    FLOAT,       NULL },
    { "contact_idx",    OFFSET_OF(UnitDynamicTable, contact_idx),    ELEMENT_SIZE_OF(UnitDynamicTable, contact_idx),    U_INT,       NULL },
    { "animation",      OFFSET_OF(UnitDynamicTable, animation),      ELEMENT_SIZE_OF(UnitDynamicTable, animation),      S_INT,       NULL },
    { "current_frame",  OFFSET_OF(UnitDynamicTable, current_frame),  ELEMENT_SIZE_OF(UnitDynamicTable, current_frame),  U_CHAR,      NULL },
    { "slot",           OFFSET_OF(UnitDynamicTable, slot),           ELEMENT_SIZE_OF(UnitDynamicTable, slot),           U_CHAR,      NULL },
    { "search_battalion", OFFSET_OF(UnitDynamicTable, search_battalion), ELEMENT_SIZE_OF(UnitDynamicTable, search_battalion), U_CHAR,  NULL },
    { "is_dead", OFFSET_OF(UnitDynamicTable, is_dead), ELEMENT_SIZE_OF(UnitDynamicTable, is_dead), BOOL,  NULL },
    { "is_target_in_range",        OFFSET_OF(UnitDynamicTable, is_target_in_range),        ELEMENT_SIZE_OF(UnitDynamicTable, is_target_in_range),        BOOL,        NULL },
    { "is_engaged",        OFFSET_OF(UnitDynamicTable, is_engaged),        ELEMENT_SIZE_OF(UnitDynamicTable, is_engaged),        BOOL,        NULL },
    { "is_present",       OFFSET_OF(UnitDynamicTable, is_present),       ELEMENT_SIZE_OF(UnitDynamicTable, is_present),       BOOL,        NULL },
    { "is_charging",       OFFSET_OF(UnitDynamicTable, is_charging),       ELEMENT_SIZE_OF(UnitDynamicTable, is_charging),       BOOL,        NULL },
    { "is_attacking",       OFFSET_OF(UnitDynamicTable, is_attacking),       ELEMENT_SIZE_OF(UnitDynamicTable, is_attacking),       BOOL,        NULL },
    { "obj_size",       0,                                           sizeof(UnitDynamicTable),                  NOT_DEFINED, NULL },

    #undef OFFSET_OF
    #undef ELEMENT_SIZE_OF

};
const ComplexFieldEntry *const unit_dynamic_table_field_table_ptr = unit_dynamic_table_field_table;

void unit_table_init(Table *player_tables, Table *enemy_tables, Unit *player_unit, Unit *enemy_unit, unsigned int battalion_count, unsigned int battalion_size) {

    UnitDynamicTable mock_friendly_dynamic_table = {0};
    UnitDynamicTable mock_enemy_dynamic_table = {0};

    allocate_mock_soa_memory(
        battalion_count * battalion_size,
        &mock_friendly_dynamic_table,
        &mock_enemy_dynamic_table
    );

    unit_dynamic_table_init(player_unit, &mock_friendly_dynamic_table, unit_complex_field_table_ptr, unit_dynamic_table_field_table_ptr, RIGHT, battalion_count * battalion_size);
    unit_dynamic_table_init(enemy_unit, &mock_enemy_dynamic_table, unit_complex_field_table_ptr, unit_dynamic_table_field_table_ptr, LEFT, battalion_count * battalion_size);

    /*UnitComparisonTable unit_tables = {
        .friendly_dynamic = (UnitDynamicTable)mock_friendly_dynamic_table,
        .enemy_dynamic = (UnitDynamicTable)mock_enemy_dynamic_table
    };*/

    player_tables->unit_tables.friendly_dynamic = mock_friendly_dynamic_table;
    player_tables->unit_tables.enemy_dynamic = mock_enemy_dynamic_table;
    enemy_tables->unit_tables.friendly_dynamic = mock_enemy_dynamic_table;
    enemy_tables->unit_tables.enemy_dynamic = mock_friendly_dynamic_table;

}

void unit_table_update(Table *tables, const Map *map, unsigned int battalion_count, unsigned int battalion_size, enum ArmyBattlefieldSide side, float dt) {
    
    BattalionTable *battalion_tables = &tables->battalion_tables;
    GeneralTable *general_tables = &tables->general_tables;
    UnitTable *unit_tables = &tables->unit_tables;
    unsigned int unit_count = battalion_size * battalion_count;
    update_enemy_boxes(tables, battalion_count, battalion_size);
    static unsigned int search_ticks[2] = {0, 0};
    const unsigned int search_tick = ++search_ticks[side == ARMY_SIDE_LEFT];
    for (unsigned int i = 0; i < unit_count; i++) {
        
        unsigned int battalion_idx = i / battalion_size;
        unsigned int friendly_idx = i;
        unit_tables->friendly_dynamic.is_present[friendly_idx] = unit_tables->friendly_dynamic.is_present[friendly_idx] & (unit_tables->friendly_dynamic.hp[friendly_idx] > 0);
        unit_tables->friendly_dynamic.is_dead[friendly_idx] = unit_tables->friendly_dynamic.is_dead[friendly_idx] | (unit_tables->friendly_dynamic.hp[friendly_idx] <= 0.0f);
        _Bool is_present = unit_tables->friendly_dynamic.is_present[friendly_idx];
        if (is_present) {
        
            _Bool is_engaged = unit_tables->friendly_dynamic.is_engaged[friendly_idx];
            _Bool is_target_in_range = unit_tables->friendly_dynamic.is_target_in_range[friendly_idx];
            const _Bool is_ranged = battalion_tables->friendly_static.is_ranged[battalion_idx];
            if (!is_engaged || !is_target_in_range) {

                unsigned int engaged_battalion_idx = battalion_tables->friendly_dynamic.target_battalion_idx[battalion_idx];
                const float fx = unit_tables->friendly_dynamic.x[friendly_idx];
                const float fy = unit_tables->friendly_dynamic.y[friendly_idx];
                enum TargetType *target_type = &unit_tables->friendly_dynamic.target_type[friendly_idx];
                unsigned int *target_idx = &unit_tables->friendly_dynamic.target_idx[friendly_idx];
                float *engage_wait = &unit_tables->friendly_dynamic.engage_wait[friendly_idx];

                unsigned char *search_battalion = &unit_tables->friendly_dynamic.search_battalion[friendly_idx];
                const _Bool may_search = ((search_tick + friendly_idx) % SEARCH_INTERVAL) == 0;
                const float reach = battalion_tables->friendly_static.range[battalion_idx];

                if (is_ranged) {

                    if (may_search) {
                        is_engaged = try_engage_enemy(fx, fy, reach, target_type, target_idx,
                                                      tables, battalion_count, battalion_size, engaged_battalion_idx, *search_battalion);
                    }

                } else {

                    enum TargetType near_type = UNKNOWN_TARGET;
                    unsigned int near_idx = -1U;
                    const unsigned int contact = unit_tables->friendly_dynamic.contact_idx[friendly_idx];
                    _Bool found = false;
                    if (contact != -1U && unit_tables->enemy_dynamic.is_present[contact] &&
                        is_enemy_in_range(fx, fy, reach, unit_tables->enemy_dynamic.x[contact], unit_tables->enemy_dynamic.y[contact])) {

                        near_type = TARGET_UNIT;
                        near_idx = contact;
                        found = true;

                    } else if (may_search) {

                        found = try_engage_enemy(fx, fy, reach, &near_type, &near_idx,
                                                 tables, battalion_count, battalion_size, engaged_battalion_idx, *search_battalion);

                    }

                    if (found) {

                        *target_type = near_type;
                        *target_idx = near_idx;
                        is_engaged = true;
                        *engage_wait = 0.0f;

                    } else if (*engage_wait < ENGAGE_WAIT) {

                        *engage_wait += dt;
                        *target_type = UNKNOWN_TARGET;
                        *target_idx = -1U;
                        is_engaged = false;

                    } else if (!is_engaged && may_search) {

                        is_engaged = try_engage_enemy(fx, fy, MEELE_SEARCH_RANGE, target_type, target_idx,
                                                      tables, battalion_count, battalion_size, engaged_battalion_idx, *search_battalion);

                    }

                }

                if (is_engaged) {
                    *search_battalion = (unsigned char)((*target_type == TARGET_UNIT) ? *target_idx / battalion_size : *target_idx);
                }

                unit_tables->friendly_dynamic.is_engaged[friendly_idx] = is_engaged;
                if (!is_engaged) unit_tables->friendly_dynamic.is_target_in_range[friendly_idx] = false;

            }

            if (is_engaged) {

                unsigned int target = unit_tables->friendly_dynamic.target_idx[friendly_idx];
                enum TargetType target_type = unit_tables->friendly_dynamic.target_type[friendly_idx];
                _Bool is_target_present = false;
                float tx = 0.0f;
                float ty = 0.0f;
                if (target_type == TARGET_GENERAL) {

                    is_target_present = general_tables->enemy_dynamic.is_present[target] & (general_tables->enemy_dynamic.hp[target] > 0.0f);
                    tx = general_tables->enemy_dynamic.x[target];
                    ty = general_tables->enemy_dynamic.y[target];

                } else if (target_type == TARGET_UNIT) {

                    is_target_present = unit_tables->enemy_dynamic.is_present[target] & (unit_tables->enemy_dynamic.hp[target] > 0.0f);
                    tx = unit_tables->enemy_dynamic.x[target];
                    ty = unit_tables->enemy_dynamic.y[target];

                } else {

                    fprintf(stderr, "unknown target\n");
                    exit(EXIT_FAILURE);

                }

                // target dead or withdrawn: let go of it
                if (!is_target_present) {
                    unit_tables->friendly_dynamic.is_engaged[friendly_idx] = false;
                    unit_tables->friendly_dynamic.target_type[friendly_idx] = UNKNOWN_TARGET;
                    unit_tables->friendly_dynamic.target_idx[friendly_idx] = -1U;
                    unit_tables->friendly_dynamic.is_target_in_range[friendly_idx] = false;
                    continue;
                }

                float fx = unit_tables->friendly_dynamic.x[friendly_idx];
                float fy = unit_tables->friendly_dynamic.y[friendly_idx];
                float range = battalion_tables->friendly_static.range[battalion_idx];
                if (unit_tables->friendly_dynamic.is_target_in_range[friendly_idx]) range *= RANGE_HYSTERESIS;
                unit_tables->friendly_dynamic.is_target_in_range[friendly_idx] = is_enemy_in_range(fx, fy, range, tx, ty);

            }

        }

    }

    if(1)resolve_attack(tables, battalion_count, battalion_size, side, dt);
    if(1)update_position(tables, map, battalion_count, battalion_size, unit_count, side);
    if (!unit_facing_update(tables, unit_count, battalion_size)) update_direction(tables, unit_count);
    if(1)animation_table_update(tables, unit_count, battalion_size);
    update_alpha(tables, unit_count, battalion_size, dt);

}

void unit_table_render(Table *tables, unsigned int battalion_count, unsigned int battalion_size) {

    unsigned int unit_count = battalion_size * battalion_count;
    for (unsigned int i = 0; i < unit_count; i++) {

        const float alpha = tables->unit_tables.friendly_dynamic.alpha[i];
        if (alpha <= 0.0f) continue;
        const enum Direction direction = tables->unit_tables.friendly_dynamic.direction[i];
        const float x = tables->unit_tables.friendly_dynamic.x[i];
        const float y = tables->unit_tables.friendly_dynamic.y[i];
        const enum BattalionType battalion_type = tables->battalion_tables.friendly_static.battalion_type[i / battalion_size];
        const unsigned char current_frame = tables->unit_tables.friendly_dynamic.current_frame[i];
        const enum Animation anim_type = tables->unit_tables.friendly_dynamic.animation[i];
        const enum Sprites sprite_type = get_battalion_spreadsheet(battalion_type).sprite_type;
        const Sprite *sprite = &engine.sprite_pack->sprite[sprite_type][anim_type];
        signed int png_width = sprite->width;
        signed int png_height = sprite->height;

        signed int sprite_frame_width = png_width / sprite->frames_count;
        signed int sprite_frame_height = png_height;

        SDL_Rect sprite_slice = {
            (sprite_frame_width * current_frame),
            0,
            sprite_frame_width,
            sprite_frame_height
        };

        SDL_Rect sprite_position = {
            (signed int)x,
            (signed int)y,
            (signed int)sprite_frame_width,
            (signed int)sprite_frame_height
        };
        
        camera_world_to_screen(&sprite_position);

        const SDL_Rect *rect1 = &sprite_slice;
        const SDL_Rect *rect2 = &sprite_position;

        SDL_Renderer *renderer = engine.renderer;
        SDL_Texture *texture = sprite->texture;

        SDL_SetTextureAlphaMod(texture, (Uint8)alpha);
        if (direction == RIGHT) {
        
            SDL_RenderCopy(renderer, texture, rect1, rect2);

        } else if (direction == LEFT) {

            SDL_RenderCopyEx(renderer, texture, rect1, rect2, 0, NULL, SDL_FLIP_HORIZONTAL);

        }
        SDL_SetTextureAlphaMod(texture, 255);

    }

}

void unit_table_destroy(void) {

    char *start_ptr = (char *)unit_table_start_address_alloc;
    char *end_ptr = (char *)memory_arena_current_pointer();
    if (start_ptr == NULL) {
        fprintf(stderr, "in unit_table_destroy, unit tables were never allocated or were already destroyed.\n");
        exit(EXIT_FAILURE);
    }

    ptrdiff_t size = end_ptr - start_ptr;
    if (size <= 0) {
        fprintf(stderr, "in unit_table_destroy, pointer difference gave either a zero or negative value.\n");
        exit(EXIT_FAILURE);
    }
    
    memset(start_ptr, 0, (size_t)size);
    memory_arena_reset_to_address(unit_table_start_address_alloc);

}

static void resolve_attack(Table *tables, unsigned int battalion_count, unsigned int battalion_size, enum ArmyBattlefieldSide side, float dt) {

    static float archer_melee_timers[2][MAX_BATTALIONS];
    float *melee_timer = archer_melee_timers[side == ARMY_SIDE_LEFT];
    for (unsigned int b = 0; b < battalion_count; b++) melee_timer[b] = fmaxf(melee_timer[b] - dt, 0.0f);
    const unsigned int unit_count = battalion_count * battalion_size;
    for (unsigned int i = 0; i < unit_count; i++) {

        if (!tables->unit_tables.friendly_dynamic.is_present[i]) continue;
        if (!tables->unit_tables.friendly_dynamic.is_engaged[i]) continue;

        float attack_timer = tables->unit_tables.friendly_dynamic.attack_timer[i] - dt;
        if (attack_timer < 0.0f) attack_timer = 0.0f;
        tables->unit_tables.friendly_dynamic.attack_timer[i] = attack_timer;
        if (attack_timer > 0.0f) continue;

        if (!tables->unit_tables.friendly_dynamic.is_target_in_range[i]) continue;

        const _Bool is_ranged = tables->battalion_tables.friendly_static.is_ranged[i / battalion_size];
        if (is_ranged) {

            // archers don't shoot on the march, nor while running away, but still defend themselves
            const _Bool is_moving = tables->battalion_order.type[i / battalion_size] == ORDER_MOVE;
            const _Bool is_routing = tables->battalion_tables.friendly_dynamic.lifecycle_state[i / battalion_size] == ROUTING;
            const _Bool holds_fire = is_moving | is_routing | (melee_timer[i / battalion_size] > 0.0f);
            const _Bool is_melee = aim_ranged_attack(tables, i, battalion_count, battalion_size, holds_fire);
            if (is_melee) melee_timer[i / battalion_size] = ARCHER_MELEE_HOLD;
            if (!is_melee) {
                if (!holds_fire) fire_arrow(tables, i, battalion_size, side, dt);
                continue;
            }

        }

        float strength = tables->battalion_tables.friendly_dynamic.strength[i / battalion_size];
        float charge_bonus = tables->battalion_tables.friendly_static.charge_bonus[i / battalion_size];
        float meele_attack = tables->battalion_tables.friendly_dynamic.meele_attack[i / battalion_size];
        unsigned int target_idx = tables->unit_tables.friendly_dynamic.target_idx[i];
        enum TargetType target_type = tables->unit_tables.friendly_dynamic.target_type[i];
        _Bool is_armor_piercing = tables->battalion_tables.friendly_static.is_armor_piercing[i / battalion_size];
        float *target_hp = NULL;
        float target_meele_defense = 0.0f;
        float target_armor = 0.0f;
        _Bool is_target_large = 0;
        
        if (target_type == TARGET_UNIT) {

            target_hp = &tables->unit_tables.enemy_dynamic.hp[target_idx];
            target_meele_defense = tables->battalion_tables.enemy_dynamic.meele_defense[target_idx / battalion_size];
            target_armor = tables->battalion_tables.enemy_static.armor[target_idx / battalion_size];
            is_target_large = tables->battalion_tables.enemy_static.is_large[target_idx / battalion_size];

        } else if (target_type == TARGET_GENERAL) {

            target_hp = &tables->general_tables.enemy_dynamic.hp[target_idx];
            target_meele_defense = tables->general_tables.enemy_dynamic.meele_defense[target_idx];
            target_armor = tables->general_tables.enemy_static.armor[target_idx];
            is_target_large = tables->general_tables.enemy_static.is_large[target_idx];

        }

        if (target_hp == NULL || *target_hp <= 0.0f) continue;

        if (cavalry_impact_holds_fire(tables, i / battalion_size) && !tables->unit_tables.friendly_dynamic.is_charging[i]) continue;
        float attack_speed = tables->battalion_tables.friendly_static.attack_speed[i / battalion_size];
        tables->unit_tables.friendly_dynamic.attack_timer[i] = (is_ranged) ? ARCHER_MELEE_SWING : attack_speed;

        // the charge counts for this unit's first swing only: the front rank spends it on impact,
        // the back ranks keep it until they reach someone (the battalion clears it when the charge ends)
        _Bool is_charging = tables->unit_tables.friendly_dynamic.is_charging[i];
        tables->unit_tables.friendly_dynamic.is_charging[i] = false;
        float damage = strength + charge_bonus * is_charging;
        damage *= (is_target_large) ? 1.5f : 1.0f;
        target_armor = (is_armor_piercing) ? target_armor / 2 : target_armor;
        damage = apply_armor(damage, target_armor);
        _Bool is_anti_large = tables->battalion_tables.friendly_static.is_anti_large[i / battalion_size];
        damage *= (is_target_large && is_anti_large) ? 1.5f : 1.0f;
        float chance = hit_chance(meele_attack + charge_bonus * is_charging, target_meele_defense);

        // a battalion flanking its ordered target hits that target's soldiers harder
        const unsigned int battalion_idx = i / battalion_size;
        const unsigned int target_battalion_idx = (target_type == TARGET_UNIT) ? target_idx / battalion_size : target_idx;
        const _Bool is_ordered_target = target_battalion_idx == tables->battalion_order.target[battalion_idx];
        const enum FlankState flank = is_ordered_target ? tables->battalion_tables.friendly_dynamic.flank_attack[battalion_idx] : FLANK_NONE;
        const _Bool is_cavalry = tables->battalion_tables.friendly_static.battalion_type[battalion_idx] == CAVALRY;
        damage *= flank_damage_multiplier(flank, is_cavalry);
        if (!is_ranged) damage *= MELEE_DAMAGE_MULTIPLIER;
        chance = fminf(chance + flank_hit_bonus(flank), MAX_FLANK_HIT_CHANCE);

        _Bool hit = roll_hit(chance);

        audio_battle_engaged();
        if (hit) *target_hp -= damage;

    }

}

// Picks a ranged unit's target right before it attacks: an enemy at arm's length first (returns true,
// the unit fights it in melee), otherwise the closest enemy in range, preferring the ordered battalion.
static _Bool aim_ranged_attack(Table *tables, unsigned int i, unsigned int battalion_count, unsigned int battalion_size, _Bool holds_fire) {

    const unsigned int b = i / battalion_size;
    const float x = tables->unit_tables.friendly_dynamic.x[i];
    const float y = tables->unit_tables.friendly_dynamic.y[i];
    const unsigned int ordered_battalion_idx = tables->battalion_tables.friendly_dynamic.target_battalion_idx[b];
    const float range = tables->battalion_tables.friendly_static.range[b];
    enum TargetType target_type = UNKNOWN_TARGET;
    unsigned int target_idx = -1U;

    if (try_engage_enemy(x, y, ARCHER_MELEE_RANGE, &target_type, &target_idx, tables, battalion_count, battalion_size, ordered_battalion_idx, -1U)) {
        tables->unit_tables.friendly_dynamic.target_type[i] = target_type;
        tables->unit_tables.friendly_dynamic.target_idx[i] = target_idx;
        return true;
    }

    if (holds_fire) return false;

    if (try_engage_enemy(x, y, range, &target_type, &target_idx, tables, battalion_count, battalion_size, ordered_battalion_idx, -1U)) {

        // the general stands in front of his men, but archers loose at the ranks; he is
        // only aimed at once his battalion has nobody left
        if (target_type == TARGET_GENERAL) {
            const unsigned int unit_idx = nearest_unit_of_battalion(x, y, tables, battalion_size, target_idx);
            if (unit_idx != -1U) {
                target_type = TARGET_UNIT;
                target_idx = unit_idx;
            }
        }

        if (target_type == TARGET_UNIT) target_idx = archer_aim_spread(tables, x, y, range, target_idx, battalion_size);
        tables->unit_tables.friendly_dynamic.target_type[i] = target_type;
        tables->unit_tables.friendly_dynamic.target_idx[i] = target_idx;

    }

    return false;

}

static unsigned int nearest_unit_of_battalion(float fx, float fy, const Table *tables, unsigned int battalion_size, unsigned int battalion_idx) {

    float best_dist = INFINITY;
    unsigned int best_idx = -1U;
    for (unsigned int k = 0; k < battalion_size; k++) {

        const unsigned int idx = battalion_idx * battalion_size + k;
        if (!tables->unit_tables.enemy_dynamic.is_present[idx]) continue;

        const float dx = tables->unit_tables.enemy_dynamic.x[idx] - fx;
        const float dy = tables->unit_tables.enemy_dynamic.y[idx] - fy;
        const float dist = dx * dx + dy * dy;
        if (dist < best_dist) {
            best_dist = dist;
            best_idx = idx;
        }

    }

    return best_idx;

}

static void fire_arrow(Table *tables, unsigned int i, unsigned int battalion_size, enum ArmyBattlefieldSide side, float dt) {

    const unsigned int b = i / battalion_size;
    const unsigned int target_idx = tables->unit_tables.friendly_dynamic.target_idx[i];
    const enum TargetType target_type = tables->unit_tables.friendly_dynamic.target_type[i];
    ProjectileLaunch launch = {
        .side = side,
        .x = tables->unit_tables.friendly_dynamic.x[i],
        .y = tables->unit_tables.friendly_dynamic.y[i],
        .damage = archer_arrow_damage(tables->battalion_tables.friendly_dynamic.strength[b]),
        .is_armor_piercing = tables->battalion_tables.friendly_static.is_armor_piercing[b]
    };

    if (target_type == TARGET_UNIT) {

        launch.target_x = tables->unit_tables.enemy_dynamic.x[target_idx];
        launch.target_y = tables->unit_tables.enemy_dynamic.y[target_idx];
        launch.target_vec_x = tables->unit_tables.enemy_dynamic.vec_x[target_idx];
        launch.target_vec_y = tables->unit_tables.enemy_dynamic.vec_y[target_idx];
        archer_lead(tables, target_idx, battalion_size, &launch.target_vec_x, &launch.target_vec_y);

    } else if (target_type == TARGET_GENERAL) {

        launch.target_x = tables->general_tables.enemy_dynamic.x[target_idx];
        launch.target_y = tables->general_tables.enemy_dynamic.y[target_idx];
        launch.target_vec_x = tables->general_tables.enemy_dynamic.vec_x[target_idx];
        launch.target_vec_y = tables->general_tables.enemy_dynamic.vec_y[target_idx];

    } else {

        return;

    }

    tables->unit_tables.friendly_dynamic.attack_timer[i] = archer_reload(tables->battalion_tables.friendly_static.attack_speed[b]);
    projectile_launch(&launch, dt);

}

static void animation_table_update(Table *tables, unsigned int unit_count, unsigned int battalion_size) {
    
    _Bool advance_frame = animation_tick();
    if (!advance_frame) return;

    #define IDLE_FRACTION 0.1f // moving slower than a tenth of walk speed counts as standing still

    for (unsigned int i = 0; i < unit_count; i++) {

        if (tables->unit_tables.friendly_dynamic.alpha[i] <= 0.0f) continue;

        const enum BattalionType battalion_type = tables->battalion_tables.friendly_static.battalion_type[i / battalion_size];
        const enum BattalionMovementMode movement_state = tables->battalion_tables.friendly_dynamic.movement_state[i / battalion_size];
        const enum BattalionLifecycle lifecycle_state = tables->battalion_tables.friendly_dynamic.lifecycle_state[i / battalion_size];
        const _Bool is_target_in_range = tables->unit_tables.friendly_dynamic.is_target_in_range[i];
        const _Bool is_present = tables->unit_tables.friendly_dynamic.is_present[i];
        const _Bool is_dead = tables->unit_tables.friendly_dynamic.is_dead[i];
        unsigned char current_frame = tables->unit_tables.friendly_dynamic.current_frame[i];
        const enum Sprites sprite_type = get_battalion_spreadsheet(battalion_type).sprite_type;
        enum Animation anim = tables->unit_tables.friendly_dynamic.animation[i];
        const Sprite *sprite = &engine.sprite_pack->sprite[sprite_type][anim];
        unsigned int frames_count = sprite->frames_count;

        // how far the unit moved this tick
        const float vx = tables->unit_tables.friendly_dynamic.vec_x[i];
        const float vy = tables->unit_tables.friendly_dynamic.vec_y[i];
        const float step = sqrtf(vx * vx + vy * vy);
        const float walk_speed = tables->battalion_tables.friendly_dynamic.speed[i / battalion_size] / 2.0f;

        enum Animation new_animation = IDLE;
        if (movement_state == WALKING) {

            new_animation = WALK;

        } else if (movement_state == RUNNING || movement_state == CHARGING || movement_state == FIGHTING) {

            if (step > walk_speed) new_animation = RUN;
            else if (step > walk_speed * IDLE_FRACTION) new_animation = WALK;

        }

        if (lifecycle_state == ROUTING) new_animation = RUN;
        const _Bool is_ranged = tables->battalion_tables.friendly_static.is_ranged[i / battalion_size];
        const _Bool holds_fire = is_ranged & (tables->battalion_order.type[i / battalion_size] == ORDER_MOVE);
        if (is_target_in_range & !holds_fire) new_animation = ATTACK_01;
        if (!is_present) new_animation = anim; // withdrawn: keeps the animation it left with
        if (is_dead) new_animation = DEATH;

        if (frames_count == 0) {
            fprintf(stderr, "Frame count is 0.\n");
            exit(EXIT_FAILURE);
        }

        // death holds its last frame, everything else loops
        if (current_frame < frames_count - 1) current_frame++;
        else if (anim != DEATH) current_frame = 0;

        if (anim != new_animation) {
            anim = new_animation;
            current_frame = 0;
            frames_count = engine.sprite_pack->sprite[sprite_type][new_animation].frames_count;
        }
    
        tables->unit_tables.friendly_dynamic.animation[i] = anim;
        tables->unit_tables.friendly_dynamic.current_frame[i] = current_frame;

    }

    #undef IDLE_FRACTION

}

static void update_alpha(Table *tables, unsigned int unit_count, unsigned int battalion_size, float dt) {

    #define FADE_SECONDS 2.0f

    for (unsigned int i = 0; i < unit_count; i++) {

        const _Bool is_present = tables->unit_tables.friendly_dynamic.is_present[i];
        float alpha = tables->unit_tables.friendly_dynamic.alpha[i];
        if (is_present | (alpha <= 0.0f)) continue;

        const _Bool is_dead = tables->unit_tables.friendly_dynamic.is_dead[i];
        const enum Animation anim = tables->unit_tables.friendly_dynamic.animation[i];
        const unsigned char current_frame = tables->unit_tables.friendly_dynamic.current_frame[i];
        const enum BattalionType battalion_type = tables->battalion_tables.friendly_static.battalion_type[i / battalion_size];
        const enum Sprites sprite_type = get_battalion_spreadsheet(battalion_type).sprite_type;
        const unsigned int frames_count = engine.sprite_pack->sprite[sprite_type][anim].frames_count;
        const _Bool is_on_last_death_frame = (anim == DEATH) & (current_frame + 1u >= frames_count);

        // withdrawn units fade right away, dead ones once the death animation sits on its last frame
        if (is_dead & !is_on_last_death_frame) continue;

        alpha -= 255.0f / FADE_SECONDS * dt;
        if (alpha < 0.0f) alpha = 0.0f;
        tables->unit_tables.friendly_dynamic.alpha[i] = alpha;

    }

    #undef FADE_SECONDS

}

static void update_position(Table *tables, const Map *map, unsigned int battalion_count, unsigned int battalion_size, unsigned int unit_count, enum ArmyBattlefieldSide side) {

    float *x = tables->unit_tables.friendly_dynamic.x;
    float *y = tables->unit_tables.friendly_dynamic.y;
    float *vec_x = tables->unit_tables.friendly_dynamic.vec_x;
    float *vec_y = tables->unit_tables.friendly_dynamic.vec_y;
    const _Bool *is_present = tables->unit_tables.friendly_dynamic.is_present;
    float *last_step_x = tables->unit_tables.friendly_dynamic.last_step_x;
    float *last_step_y = tables->unit_tables.friendly_dynamic.last_step_y;
    float start_x[unit_count];
    float start_y[unit_count];

    for (unsigned int i = 0; i < unit_count; i++) {
        vec_x[i] = 0.0f;
        vec_y[i] = 0.0f;
        start_x[i] = x[i];
        start_y[i] = y[i];
    }

    formation_update(tables,
                battalion_count, unit_count, battalion_size,
                UNIT_WIDTH, UNIT_HEIGHT, PADDING_X, PADDING_Y,
                DISTANCE, CATCH_UP);
    steer_headless_units(
        tables, battalion_count, unit_count, battalion_size,
        UNIT_WIDTH, UNIT_HEIGHT, PADDING_X, PADDING_Y, CATCH_UP);
    steer_collapsed_cavalry(tables, battalion_count, unit_count, battalion_size, UNIT_WIDTH, UNIT_HEIGHT, CATCH_UP);
    if(0)get_close_to_engaged_target(tables, unit_count, battalion_size, CATCH_UP);

    routing_units(tables, unit_count, battalion_size, side);

    steer_around_friends(tables, battalion_count, battalion_size);

    cavalry_impact_crawl(tables, battalion_count, battalion_size);
    move_units_by_vec(tables, unit_count, battalion_size, CATCH_UP);

    resolve_collisions_by_battalion(x, y, is_present, battalion_count, battalion_size, MIN_DIST, PASSES);
    resolve_collisions_with_enemy(tables, battalion_count, battalion_size, ENEMY_MIN_DIST, ENEMY_PASSES);
    cavalry_impact_step(tables, battalion_count, battalion_size);

    apply_map_bounds(tables, map, unit_count, battalion_size, UNIT_WIDTH, UNIT_HEIGHT);

    for (unsigned int i = 0; i < unit_count; i++) {
        last_step_x[i] = x[i] - start_x[i];
        last_step_y[i] = y[i] - start_y[i];
    }

    #undef DISTANCE
    #undef UNIT_WIDTH
    #undef UNIT_HEIGHT
    #undef PADDING_X
    #undef PADDING_Y
    #undef CATCH_UP
    #undef MIN_DIST
    #undef PASSES
    #undef ENEMY_PASSES

}

static void apply_map_bounds(Table *tables, const Map *map, unsigned int unit_count, unsigned int battalion_size, float unit_w, float unit_h) {

    float *x = tables->unit_tables.friendly_dynamic.x;
    float *y = tables->unit_tables.friendly_dynamic.y;
    _Bool *is_present = tables->unit_tables.friendly_dynamic.is_present;

    for (unsigned int i = 0; i < unit_count; i++) {

        if (!is_present[i]) continue;

        const _Bool is_routing = tables->battalion_tables.friendly_dynamic.lifecycle_state[i / battalion_size] == ROUTING;
        const _Bool is_outside = (x[i] < map->mapLeftLimit) | (x[i] + unit_w > map->mapRightLimit) |
                                 (y[i] < map->mapTopLimit) | (y[i] + unit_h > map->mapBottomLimit);

        if (is_routing & is_outside) is_present[i] = false;
        else keep_inside_map(&x[i], &y[i], map, unit_w, unit_h);

    }

}

static void keep_inside_map(float *x, float *y, const Map *map, float w, float h) {

    if (*x < map->mapLeftLimit) *x = map->mapLeftLimit;
    if (*x > map->mapRightLimit - w) *x = map->mapRightLimit - w;
    if (*y < map->mapTopLimit) *y = map->mapTopLimit;
    if (*y > map->mapBottomLimit - h) *y = map->mapBottomLimit - h;

}

static void get_close_to_engaged_target(Table *tables, unsigned int unit_count, unsigned int battalion_size, float catch_up) {

    for (unsigned int i = 0; i < unit_count; i++) {

        if (!tables->unit_tables.friendly_dynamic.is_present[i]) continue;
        if (!is_unit_going_for_target(tables, i, battalion_size)) continue;
        if (tables->unit_tables.friendly_dynamic.is_target_in_range[i]) continue;

        float x = tables->unit_tables.friendly_dynamic.x[i];
        float y = tables->unit_tables.friendly_dynamic.y[i];
        const unsigned int target_idx = tables->unit_tables.friendly_dynamic.target_idx[i];
        const enum TargetType target_type = tables->unit_tables.friendly_dynamic.target_type[i];
        float target_x = 0.0f;
        float target_y = 0.0f;
        if (target_type == TARGET_UNIT) {
            target_x = tables->unit_tables.enemy_dynamic.x[target_idx];
            target_y = tables->unit_tables.enemy_dynamic.y[target_idx];
        } else if (target_type == TARGET_GENERAL) {
            target_x = tables->general_tables.enemy_dynamic.x[target_idx];
            target_y = tables->general_tables.enemy_dynamic.y[target_idx];
        }

        const float dx = target_x - x;
        const float dy = target_y - y;
        const float len = sqrtf(dx * dx + dy * dy);
        if (len < 0.0001f) continue;

        const unsigned int b = i / battalion_size;
        const float range = tables->battalion_tables.friendly_static.range[b];
        const _Bool is_charging = tables->unit_tables.friendly_dynamic.is_charging[i];
        const float speed = tables->battalion_tables.friendly_dynamic.speed[b];
        float step = len - range * ENGAGED_STOP_FRACTION;
        const float max_step = speed * (is_charging ? catch_up : ENGAGED_APPROACH);
        if (step <= 0.0f) continue;
        if (step > max_step) step = max_step;

        tables->unit_tables.friendly_dynamic.vec_x[i] += dx / len * step;
        tables->unit_tables.friendly_dynamic.vec_y[i] += dy / len * step;

    }

}

static float push_power(const UnitDynamicTable *units, const BattalionStaticTable *battalion_static, const BattalionDynamicTable *battalion_dynamic, unsigned int i, unsigned int battalion_size, _Bool against_large) {

    const unsigned int b = i / battalion_size;
    if (battalion_dynamic->lifecycle_state[b] == ROUTING) return 0.0f;

    const _Bool is_large = battalion_static->is_large[b];
    const _Bool is_charging = units->is_charging[i];
    if (against_large) return (is_large & is_charging) ? PUSH_CHARGE_EQUAL : 0.0f;
    if (is_large) return is_charging ? PUSH_LARGE_CHARGING : PUSH_LARGE;
    return is_charging ? PUSH_CHARGE_EQUAL : 0.0f;

}

static void resolve_collisions_with_enemy(Table *tables, unsigned int battalion_count, unsigned int battalion_size, float min_dist, unsigned int passes) {

    UnitDynamicTable *own = &tables->unit_tables.friendly_dynamic;
    const UnitDynamicTable *enemy = &tables->unit_tables.enemy_dynamic;
    const BattalionStaticTable *own_static = &tables->battalion_tables.friendly_static;
    const BattalionDynamicTable *own_dynamic = &tables->battalion_tables.friendly_dynamic;
    const BattalionStaticTable *enemy_static = &tables->battalion_tables.enemy_static;
    const BattalionDynamicTable *enemy_dynamic = &tables->battalion_tables.enemy_dynamic;
    const float reach2 = BATTALION_REACH * BATTALION_REACH;
    const float min_dist2 = min_dist * min_dist;
    const unsigned int unit_count = battalion_count * battalion_size;

    float power_vs_small[unit_count];
    float power_vs_large[unit_count];
    float inverse_speed[unit_count];
    for (unsigned int i = 0; i < unit_count; i++) {

        power_vs_small[i] = push_power(own, own_static, own_dynamic, i, battalion_size, false);
        power_vs_large[i] = push_power(own, own_static, own_dynamic, i, battalion_size, true);
        const float speed = own_dynamic->speed[i / battalion_size];
        inverse_speed[i] = (speed > 0.0001f) ? 1.0f / speed : 0.0f;

    }

    float (*box)[4] = enemy_box;
    const _Bool *has_units = enemy_box_valid;
    unsigned int *contact_idx = own->contact_idx;
    for (unsigned int i = 0; i < unit_count; i++) contact_idx[i] = -1U;

    for (unsigned int pass = 0; pass < passes; pass++) {

        for (unsigned int ob = 0; ob < battalion_count; ob++) {

            for (unsigned int eb = 0; eb < battalion_count; eb++) {

                const float bdx = enemy_dynamic->x[eb] - own_dynamic->x[ob];
                const float bdy = enemy_dynamic->y[eb] - own_dynamic->y[ob];
                if (bdx * bdx + bdy * bdy > reach2) continue;
                if (!has_units[eb]) continue;

                for (unsigned int k = 0; k < battalion_size; k++) {

                    const unsigned int i = ob * battalion_size + k;
                    if (!own->is_present[i]) continue;
                    const float power = enemy_static->is_large[eb] ? power_vs_large[i] : power_vs_small[i];
                    if (own->x[i] < box[eb][0] - min_dist || own->x[i] > box[eb][1] + min_dist ||
                        own->y[i] < box[eb][2] - min_dist || own->y[i] > box[eb][3] + min_dist) continue;

                    for (unsigned int m = 0; m < battalion_size; m++) {

                        const unsigned int j = eb * battalion_size + m;
                        if (!enemy->is_present[j]) continue;

                        float dx = own->x[i] - enemy->x[j];
                        float dy = own->y[i] - enemy->y[j];
                        const float d2 = dx * dx + dy * dy;
                        if (d2 >= min_dist2) continue;
                        contact_idx[i] = j;

                        float d = sqrtf(d2);
                        if (d < 0.0001f) {
                            dx = (i & 1) ? 1.0f : -1.0f;
                            dy = 0.0f;
                            d = 1.0f;
                        }

                        float momentum = -(own->last_step_x[i] * dx + own->last_step_y[i] * dy) / d * inverse_speed[i];
                        if (momentum < 0.0f) momentum = 0.0f;
                        if (momentum > 1.0f) momentum = 1.0f;
                        const float push = (min_dist - d) * (1.0f - power * momentum);

                        own->x[i] += dx / d * push;
                        own->y[i] += dy / d * push;

                    }

                }

            }

        }

    }

}

static void routing_units(Table *tables, unsigned int unit_count, unsigned int battalion_size, enum ArmyBattlefieldSide side) {

    for (unsigned int i = 0; i < unit_count; i++) {

        const _Bool is_present = tables->unit_tables.friendly_dynamic.is_present[i];
        const _Bool is_withdrawn = !is_present & !tables->unit_tables.friendly_dynamic.is_dead[i];
        const _Bool is_routing = tables->battalion_tables.friendly_dynamic.lifecycle_state[i / battalion_size] == ROUTING;

        if ((is_present & is_routing) | is_withdrawn) {

            float speed = tables->battalion_tables.friendly_dynamic.speed[i / battalion_size];
            tables->unit_tables.friendly_dynamic.vec_x[i] = (side == ARMY_SIDE_LEFT) ? -speed : speed;
            tables->unit_tables.friendly_dynamic.vec_y[i] = 0.0f;

        }

    }

}

static void move_units_by_vec(Table *tables, unsigned int unit_count, unsigned int battalion_size, float catch_up) {

    float *x = tables->unit_tables.friendly_dynamic.x;
    float *y = tables->unit_tables.friendly_dynamic.y;
    float *vec_x = tables->unit_tables.friendly_dynamic.vec_x;
    float *vec_y = tables->unit_tables.friendly_dynamic.vec_y;
    const _Bool *is_dead = tables->unit_tables.friendly_dynamic.is_dead;
    const float *alpha = tables->unit_tables.friendly_dynamic.alpha;

    for (unsigned int i = 0; i < unit_count; i++) {

        // present units and fading withdrawn ones move, the dead stay where they fell
        if (is_dead[i] | (alpha[i] <= 0.0f)) continue;

        // clamp vec to the most this unit may move in one tick
        const float max_step = tables->battalion_tables.friendly_dynamic.speed[i / battalion_size] * catch_up;
        const float len2 = vec_x[i] * vec_x[i] + vec_y[i] * vec_y[i];
        if (len2 > max_step * max_step) {
            const float k = max_step / sqrtf(len2);
            vec_x[i] *= k;
            vec_y[i] *= k;
        }

        x[i] += vec_x[i];
        y[i] += vec_y[i];

    }

}

static void update_direction(Table *tables, unsigned int unit_count) {

    for(unsigned int i = 0; i < unit_count; i++) {

        /*float vx = tables->unit_tables.friendly_dynamic.vec_x[i];
        float vy = tables->unit_tables.friendly_dynamic.vec_y[i];
        enum Direction direction = tables->unit_tables.friendly_dynamic.direction[i];
        float dir = direction_from_vec(vx, vy, direction == LEFT ? 2.0f : 0.0f);
        direction = (dir < 2.0f) ? RIGHT : LEFT;
        tables->unit_tables.friendly_dynamic.direction[i] = direction;*/

        float vx = tables->unit_tables.friendly_dynamic.vec_x[i];
        if (vx > 0.05f) tables->unit_tables.friendly_dynamic.direction[i] = RIGHT;
        else if (vx < -0.05f) tables->unit_tables.friendly_dynamic.direction[i] = LEFT;
    }

}
/*
#define PI 3.14159274f
#define DIR_STEPS 4.0f
static float direction_from_vec(float vec_x, float vec_y, float fallback) {
    if (vec_x * vec_x + vec_y * vec_y < 0.0001f) return fallback;

    float angle = atan2f(vec_y, vec_x);
    return wrap_direction(angle * (DIR_STEPS / (2.0f * PI)));
}

static float wrap_direction(float dir) {
    dir = fmodf(dir, DIR_STEPS);
    if (dir < 0.0f) dir += DIR_STEPS;
    return dir;
}
#undef PI
#undef DIR_STEPS
*/
static _Bool try_engage_enemy(float fx, float fy, float search_range, enum TargetType *target_type, unsigned int *target_idx, Table *tables, unsigned int battalion_count, unsigned int battalion_size, unsigned int engaged_battalion_idx, unsigned int preferred_battalion_idx) {

    #define BATTALION_SPREAD 400.0f

    float best_dist = search_range * search_range;
    enum TargetType best_type = UNKNOWN_TARGET;
    unsigned int best_idx = -1U;

    if (engaged_battalion_idx < battalion_count && tables->battalion_tables.enemy_dynamic.is_present[engaged_battalion_idx] &&
        box_distance2(engaged_battalion_idx, fx, fy) <= best_dist) {
        search_enemy_battalion(fx, fy, tables, battalion_size, engaged_battalion_idx, &best_dist, &best_type, &best_idx);
    }

    if (best_type == UNKNOWN_TARGET) {

        const float reach = search_range + BATTALION_SPREAD;

        if (preferred_battalion_idx < battalion_count && preferred_battalion_idx != engaged_battalion_idx &&
            tables->battalion_tables.enemy_dynamic.is_present[preferred_battalion_idx] &&
            box_distance2(preferred_battalion_idx, fx, fy) <= best_dist) {
            search_enemy_battalion(fx, fy, tables, battalion_size, preferred_battalion_idx, &best_dist, &best_type, &best_idx);
        }

        for (unsigned int b = 0; b < battalion_count; b++) {

            if (b == engaged_battalion_idx || b == preferred_battalion_idx) continue;
            if (!tables->battalion_tables.enemy_dynamic.is_present[b]) continue;

            const float dx = tables->battalion_tables.enemy_dynamic.x[b] - fx;
            const float dy = tables->battalion_tables.enemy_dynamic.y[b] - fy;
            if (dx * dx + dy * dy > reach * reach) continue;
            if (box_distance2(b, fx, fy) > best_dist) continue;

            search_enemy_battalion(fx, fy, tables, battalion_size, b, &best_dist, &best_type, &best_idx);

        }

    }

    *target_type = best_type;
    *target_idx = best_idx;

    #undef BATTALION_SPREAD

    return best_type != UNKNOWN_TARGET;

}

static void search_enemy_battalion(float fx, float fy, const Table *tables, unsigned int battalion_size, unsigned int battalion_idx, float *best_dist, enum TargetType *best_type, unsigned int *best_idx) {

    float nearest_guard = INFINITY;
    for (unsigned int k = 0; k < battalion_size; k++) {

        const unsigned int idx = battalion_idx * battalion_size + k;
        if (!tables->unit_tables.enemy_dynamic.is_present[idx]) continue;

        const float tx = tables->unit_tables.enemy_dynamic.x[idx];
        const float ty = tables->unit_tables.enemy_dynamic.y[idx];
        if (tx == 0 || ty == 0) continue;

        const float dx = tx - fx;
        const float dy = ty - fy;
        const float dist = dx * dx + dy * dy;
        if (dist < nearest_guard) nearest_guard = dist;
        if (dist <= *best_dist) {
            *best_dist = dist;
            *best_type = TARGET_UNIT;
            *best_idx = idx;
        }

    }

    if (tables->general_tables.enemy_dynamic.is_present[battalion_idx]) {

        const float dx = tables->general_tables.enemy_dynamic.x[battalion_idx] - fx;
        const float dy = tables->general_tables.enemy_dynamic.y[battalion_idx] - fy;
        const float dist = dx * dx + dy * dy;
        // bodyguard rule, as for arrows: the general is only reached once he is clearly ahead of his men
        const float screened = sqrtf(dist) + GENERAL_SCREEN;
        if (dist <= *best_dist && screened * screened < nearest_guard) {
            *best_dist = dist;
            *best_type = TARGET_GENERAL;
            *best_idx = battalion_idx;
        }

    }

}

/*void try_engage_enemy(float fx, float fy, _Bool is_ranged, enum TargetType *target_type, unsigned int *target_idx) {

    if (is_ranged) {

    } else {

        #define MEELE_SEARCH_RANGE 300

        for (unsigned int i = 0; i < enemy_battalion_count; i++) {


            float tx = battalion_tables.enemy_dynamic.x[i];
            float ty = battalion_tables.enemy_dynamic.y[i];

            float dx = tx - fx;
            float dy = ty - fy;
            if (dx * dx + dy * dy) <= (MEELE_SEARCH_RANGE * MEELE_SEARCH_RANGE) {

                if ()

            }

        }

    }

}*/

static _Bool is_enemy_in_range(float fx, float fy, float range, float tx, float ty) {

    float dx = tx - fx;
    float dy = ty - fy;
    return (dx * dx + dy * dy) <= (range * range);

}

static void unit_dynamic_table_init(
    Unit *unit,
    UnitDynamicTable *mock_dynamic_table,
    const ComplexFieldEntry *unit_field_table_ptr,
    const ComplexFieldEntry *mock_dynamic_field_table,
    enum Direction dir,
    unsigned int unit_count) {

    aos_soa_transform(unit, (void **)mock_dynamic_table, unit_field_table_ptr, mock_dynamic_field_table, unit_count, 3,
    "hp", "x", "y");

    for (unsigned int i = 0; i < unit_count; i++) {

        const _Bool is_dead = mock_dynamic_table->hp[i] <= 0.0f;

        mock_dynamic_table->animation[i] = IDLE;
        mock_dynamic_table->is_present[i] = !is_dead;
        mock_dynamic_table->is_dead[i] = is_dead;
        mock_dynamic_table->alpha[i] = is_dead ? 0.0f : 255.0f;
        mock_dynamic_table->current_frame[i] = 0;
        mock_dynamic_table->slot[i] = 0;
        mock_dynamic_table->last_step_x[i] = 0.0f;
        mock_dynamic_table->last_step_y[i] = 0.0f;
        mock_dynamic_table->engage_wait[i] = 0.0f;
        mock_dynamic_table->contact_idx[i] = -1U;
        mock_dynamic_table->search_battalion[i] = UCHAR_MAX;
        mock_dynamic_table->direction[i] = dir;
        mock_dynamic_table->is_charging[i] = false;

    }

}

static void allocate_mock_soa_memory(
    unsigned int obj_count,
    UnitDynamicTable *mock_friendly_dynamic_table,
    UnitDynamicTable *mock_enemy_dynamic_table) {

    unit_table_start_address_alloc = memory_arena_current_pointer();
    allocate_mem_for_mock(obj_count, unit_dynamic_table_field_table_ptr, mock_friendly_dynamic_table);
    allocate_mem_for_mock(obj_count, unit_dynamic_table_field_table_ptr, mock_enemy_dynamic_table);

}

static void allocate_mem_for_mock(unsigned int obj_count, const ComplexFieldEntry *field_table, void *mock) {

    unsigned int fields_count = complex_field_table_fields_count(field_table);
    size_t size = 0;
    size_t alignment = 64;
    for (unsigned int i = 0; i < fields_count; i++) {

        size = field_table[i].size * obj_count;
        //alignment = size & -size;
        //alignment = (alignment <= 64) ? alignment : 64;

        size_t size_padded = (size + 63) & ~(size_t)63;
        void **dest = (void **)((char *)mock + field_table[i].offset);
        *dest = memory_arena_push(size_padded, alignment);

    }

}

static void update_enemy_boxes(const Table *tables, unsigned int battalion_count, unsigned int battalion_size) {

    const UnitDynamicTable *enemy = &tables->unit_tables.enemy_dynamic;
    const GeneralDynamicTable *general = &tables->general_tables.enemy_dynamic;

    for (unsigned int b = 0; b < battalion_count; b++) {

        _Bool any = false;
        float *box = enemy_box[b];
        for (unsigned int m = 0; m < battalion_size; m++) {

            const unsigned int j = b * battalion_size + m;
            if (!enemy->is_present[j]) continue;
            if (!any) {
                box[0] = box[1] = enemy->x[j];
                box[2] = box[3] = enemy->y[j];
                any = true;
                continue;
            }
            if (enemy->x[j] < box[0]) box[0] = enemy->x[j];
            if (enemy->x[j] > box[1]) box[1] = enemy->x[j];
            if (enemy->y[j] < box[2]) box[2] = enemy->y[j];
            if (enemy->y[j] > box[3]) box[3] = enemy->y[j];

        }

        if (general->is_present[b]) {
            const float gx = general->x[b];
            const float gy = general->y[b];
            if (!any) {
                box[0] = box[1] = gx;
                box[2] = box[3] = gy;
                any = true;
            } else {
                if (gx < box[0]) box[0] = gx;
                if (gx > box[1]) box[1] = gx;
                if (gy < box[2]) box[2] = gy;
                if (gy > box[3]) box[3] = gy;
            }
        }

        enemy_box_valid[b] = any;

    }

}

static float box_distance2(unsigned int b, float x, float y) {

    if (!enemy_box_valid[b]) return INFINITY;
    const float *box = enemy_box[b];
    float dx = 0.0f;
    float dy = 0.0f;
    if (x < box[0]) dx = box[0] - x;
    else if (x > box[1]) dx = x - box[1];
    if (y < box[2]) dy = box[2] - y;
    else if (y > box[3]) dy = y - box[3];
    return dx * dx + dy * dy;

}
