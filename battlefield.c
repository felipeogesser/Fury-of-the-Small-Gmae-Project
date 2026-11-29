#include "battlefield.h"
#include "formed_line.h"
#include "cavalry_impact.h"
#include "battle_countdown.h"
#include "battlefield_internal.h"
#include "battlefield_grid.h"
#include "battlefield_grid_internal.h"
#include "battlefield_scenery.h"
#include "battlefield_hud.h"
#include "battlefield_pick.h"
#include "battle_controls.h"
#include "army_health.h"
#include "animation.h"
#include "armies_internal.h"
#include "battalion.h"
#include "battalion_internal.h"
#include "camera.h"
#include "contract.h"
#include "contract_types.h"
#include "engine_internal.h"
#include "game_state.h"
#include "game_state_internal.h"
#include "general.h"
#include "general_internal.h"
#include "letter_internal.h"
#include "load_armies.h"
#include "mailbag.h"
#include "mailbag_internal.h"
#include "mailroom.h"
#include "maps_internal.h"
#include "memory_arena.h"
#include "player.h"
#include "player_internal.h"
#include "player_collision.h"
#include "quadrant.h"
#include "quadrant_internal.h"
#include "rng.h"
#include "scene_handler.h"
#include "unit_collision.h"
#include "unit.h"
#include "unit_internal.h"
#include "window_settings.h"
#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stdio.h>

#include "ai_order.h"
#include "ai_order_internal.h"
#include "table.h"
#include "table_internal.h"
#include "battalion_table.h"
#include "general_table.h"
#include "spreadsheet_types.h"
#include "unit_table.h"

#include "baking.h"
#include "shared_memory_control.h"
#include "shared_memory_orders.h"
#include "battle_outcome.h"
#include "battle_step.h"
#include "flank.h"
#include "projectile.h"
#include "spreadsheet.h"
#include "sprites_internal.h"

// private prototypes
static Armies *load_armies_onto_battlefield(GeneralPayload **general_payload, unsigned int armies_count, unsigned int battalion_size);
//static void render_generals(void);
//static void render_units(void);
//static _Bool is_battle_over(Table *player_tables, Table *enemy_tables, unsigned int battalion_count);
static void update_balance_of_power(Table *player_tables, Table *enemy_tables, unsigned int battalion_count, unsigned int battalion_size, signed int *balance_of_power);
static SDL_Texture *create_army_marker_texture(SDL_Renderer *renderer);
static void render_army_markers(Table *tables, unsigned int battalion_size, unsigned int first_battalion, unsigned int last_battalion, Uint8 r, Uint8 g, Uint8 b);

static SDL_Texture *army_marker_texture = NULL;
static _Bool show_army_markers = false;

#define UNIT_MARKER_W 30
#define UNIT_MARKER_H 12
#define GENERAL_MARKER_W 60
#define GENERAL_MARKER_H 24
#define MARKER_FOOT_OFFSET 40
#define MARKER_ALPHA 150

_Bool show_quads = false;
_Bool update_formation = false;
_Bool update_units_formation = false;
_Bool update_battalions_formation = false; 

Battlefield battlefield = {0};

void battlefield_init(void) {

    engine.battlefield = &battlefield;

    Mailbag mailbag = mailroom_fetch_new_letters();

    for (unsigned int i = 0, j = 0; i < mailbag.new_letter_count; i++) {

        Contract *contract = mailbag.letters[i].contract;
        if (check_contract(contract)) {

            battlefield.general_payload[j++] = (GeneralPayload *)sign_contract(contract);

        }

    }    

    camera_init();
    animation_init();
    //init_general_battalion_taxonomy();

    float player_size = 30.0f;
    float player_spawn_x = ((float)engine.map->mapLeftLimit + (float)engine.map->mapRightLimit - player_size) / 2.0f;
    float player_spawn_y = ((float)engine.map->mapTopLimit + (float)engine.map->mapBottomLimit - player_size) / 2.0f;
    unsigned int player_id = create_player(50 ,1000, "lipe", player_spawn_x, player_spawn_y, player_size, player_size, true, 4, 150.0f, 2.4f);
    engine.player = get_player(player_id);

    unsigned int armies_count = 2;
    unsigned int battalion_size = 50;
    battlefield.battalion_count = battlefield.general_payload[0]->general_count + battlefield.general_payload[1]->general_count;
    unsigned int battalion_count = battlefield.battalion_count / 2; // battalion_count of each side, since both sides alwasy have same amount of battalions at start of battle
    Armies *armies = load_armies_onto_battlefield(battlefield.general_payload, armies_count, battalion_size);
    battlefield.battalion_size = battalion_size;
    battlefield.balance_of_power = 0;

    Battalion *player_battalion = armies->army[0].battalions;
    Battalion *enemy_battalion = armies->army[1].battalions;
    General *player_general = armies->army[0].general;
    General *enemy_general = armies->army[1].general;
    Unit *player_unit = armies->army[0].battalions->unit;
    Unit *enemy_unit = armies->army[1].battalions->unit;
    battalion_table_init(&battlefield.player_tables, &battlefield.enemy_tables, player_battalion, enemy_battalion, battalion_count);
    battalion_order_table_init(&battlefield.player_tables, &battlefield.enemy_tables, battalion_count);
    general_table_init(&battlefield.player_tables, &battlefield.enemy_tables, player_general, enemy_general, battalion_count);
    unit_table_init(&battlefield.player_tables, &battlefield.enemy_tables, player_unit, enemy_unit, battalion_count, battalion_size);

    battlefield.tick = 0;
    battlefield_hud_reset(battalion_count, battalion_size);
    battle_controls_reset();
    battle_countdown_reset();
    projectile_reset();

    set_table_shared_memory_span(battalion_table_span_base_ptr, &battlefield.player_tables, battalion_count);
    shared_memory_control_set_map(shared_memory_control_base_ptr, engine.map);
    shared_memory_control_set_timing(shared_memory_control_base_ptr, BATTLE_TICK_DT, BATTLE_TICKS_PER_DECISION, BATTLE_MAX_TICKS);
    battle_step_reset();
    formed_line_reset();
    cavalry_impact_reset();
    shared_memory_control_begin_battle(shared_memory_control_base_ptr, battalion_count);
    rng_begin_battle(shared_memory_control_episode_index(shared_memory_control_base_ptr));
    
    mailbag_letters_destroy(&mailbag);

    if (army_marker_texture == NULL) {
        army_marker_texture = create_army_marker_texture(engine.renderer);
    }
    //calculateAmountOfQuadrants();
    //init_grids();
    //initialCheckUnitQuadrant(engine.armies, engine.game, engine.battlefield_grid);
    //renderQuadrantsSetup(engine.armies, engine.game);

    size_t memory_used = memory_arena_memory_used();
    printf("memory used: %zu\n", memory_used);

}
void debug_print_battalions(const Table *t, unsigned int battalion_count, const char *name);

void battlefield_input(SDL_Event *e) {

    /*if (e->key.keysym.sym == SDLK_1) show_quads = !show_quads;
    if (e->key.keysym.sym == SDLK_2) update_formation = true;
    if (e->key.keysym.sym == SDLK_3) update_units_formation = true;
    if (e->key.keysym.sym == SDLK_4) update_battalions_formation = true;*/

    if(0)debug_print_battalions(&battlefield.player_tables, 5, "playr");

    if (battle_controls_input(e)) return;
    if (battlefield_hud_input(e)) return;

    _Bool is_picked_enemy = false;
    unsigned int picked_battalion = 0;
    if (e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_LEFT &&
        battlefield_pick_battalion(&battlefield.player_tables, &battlefield.enemy_tables, battlefield.battalion_count / 2, battlefield.battalion_size, e->button.x, e->button.y, &is_picked_enemy, &picked_battalion)) {
        battlefield_hud_select(is_picked_enemy, picked_battalion);
        return;
    }

    Player *player = engine.player;
        
    if (e->type == SDL_KEYUP) {
        switch (e->key.keysym.sym) {
            case SDLK_UP    : player->dir_up    = 0;
                break;
            case SDLK_DOWN  : player->dir_down  = 0;
                break;
            case SDLK_LEFT  : player->dir_left  = 0;
                break;
            case SDLK_RIGHT : player->dir_right = 0;
                break;
        }
    }
    
    if (e->type == SDL_KEYDOWN){
        switch (e->key.keysym.sym) {
            case SDLK_UP    : player->dir_up    = -player->speed;
                break;
            case SDLK_DOWN  : player->dir_down  =  player->speed;
                break;
            case SDLK_LEFT  : player->dir_left  = -player->speed;
                break;
            case SDLK_RIGHT : player->dir_right =  player->speed;
                break;
        }
    }

    camera_input(e);

    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_a) show_army_markers = true;
    if (e->type == SDL_KEYUP && e->key.keysym.sym == SDLK_a) show_army_markers = false;

}


void debug_print_battalions(const Table *t, unsigned int battalion_count, const char *name) {
    const BattalionDynamicTable *bd = &t->battalion_tables.friendly_dynamic;
    const BattalionStaticTable  *bs = &t->battalion_tables.friendly_static;
    const GeneralDynamicTable   *gd = &t->general_tables.friendly_dynamic;
    const BattalionOrderTable   *o  = &t->battalion_order;

    for (unsigned int i = 0; i < battalion_count; i++) {
        printf("%s b%u | life %d move %d ctrl %d pres %d engaging %d"
               " | hp %.1f fatigue %.1f morale %.1f start %u dead %u wd %u"
               " | order %d pace %d tgt %u dest %.0f,%.0f"
               " | gen %.0f,%.0f vec %.2f,%.2f goto %.0f,%.0f\n",
               name, i,
               (int)bd->lifecycle_state[i], (int)bd->movement_state[i],
               bd->is_controllable[i], bd->is_present[i], bd->is_engaging[i],
               (double)bd->hp[i], (double)bd->fatigue[i], (double)bd->morale[i], bs->start_entity_count[i],
               bd->dead_entity_count[i], bd->withdrawed_entity_count[i],
               (int)o->type[i], (int)o->pace[i], o->target[i], (double)o->dest_x[i], (double)o->dest_y[i],
               (double)gd->x[i], (double)gd->y[i], (double)gd->vec_x[i], (double)gd->vec_y[i], (double)gd->order_x[i], (double)gd->order_y[i]);
    }
}
void battlefield_update(float frame_dt) {

    (void)frame_dt;
    const float dt = BATTLE_TICK_DT;
    unsigned int battalion_count = battlefield.battalion_count / 2; // battalion_count of each side, since both sides alwasy have same amount of battalions at start of battle
    unsigned int battalion_size = battlefield.battalion_size;
    Table *player_tables = &battlefield.player_tables;
    Table *enemy_tables = &battlefield.enemy_tables;
    signed int *balance_of_power = &battlefield.balance_of_power;

    update_balance_of_power(player_tables, enemy_tables, battalion_count, battalion_size, balance_of_power);

    battalion_table_update(spreadsheet_ptr, player_tables, *balance_of_power, battalion_count, battalion_size, dt);
    battalion_table_update(spreadsheet_ptr, enemy_tables, -*balance_of_power, battalion_count, battalion_size, dt);

    general_table_update(player_tables, engine.map, ARMY_SIDE_LEFT, battalion_count, battalion_size, dt);
    general_table_update(enemy_tables, engine.map, ARMY_SIDE_RIGHT, battalion_count, battalion_size, dt);

    flank_update(player_tables, enemy_tables, battalion_count, battalion_size);

    unit_table_update(player_tables, engine.map, battalion_count, battalion_size, ARMY_SIDE_LEFT, dt);
    unit_table_update(enemy_tables, engine.map, battalion_count, battalion_size, ARMY_SIDE_RIGHT, dt);

    projectile_update(player_tables, enemy_tables, battalion_count, battalion_size, dt);

    battlefield.tick++;

    if (shared_memory_control_episode_result(shared_memory_control_base_ptr) == EPISODE_RUNNING) {

        enum EpisodeResult result = battle_outcome_evaluate(player_tables, enemy_tables, battalion_count, battlefield.tick);
        if (result != EPISODE_RUNNING) {
            shared_memory_control_set_episode_result(shared_memory_control_base_ptr, result);
        }

    }

}

void battlefield_update_view(void) {

    calculate_player_movement(engine.game);
    player_map_edge_collision(engine.game, engine.map, engine.player);
    update_player(engine.game);
    camera_update();
    update_game_state();

}

void battlefield_render(void) {

    //Armies *armies = engine.armies;
    Map *map = engine.map;
    Player *player = engine.player;
    SDL_Renderer *renderer = engine.renderer;

    battlefield_scenery_render_background(renderer, map);

    SDL_Rect player_render = {
        (signed int)player->playerPositionX,
        (signed int)player->playerPositionY,
        (signed int)player->playerDimensionX,
        (signed int)player->playerDimensionY};
    camera_world_to_screen(&player_render);
    SDL_SetRenderDrawColor(renderer, 255, 104, 230, 255);
    SDL_RenderFillRect(renderer, &player_render);

    _Bool is_selected_enemy = false;
    unsigned int selected_battalion = 0;
    if (show_army_markers && army_marker_texture != NULL) {
        render_army_markers(&battlefield.player_tables, battlefield.battalion_size, 0, battlefield.battalion_count / 2, 60, 200, 60);
        render_army_markers(&battlefield.enemy_tables, battlefield.battalion_size, 0, battlefield.battalion_count / 2, 220, 50, 50);
    } else if (army_marker_texture != NULL && battlefield_hud_selected_battalion(&is_selected_enemy, &selected_battalion)) {
        if (is_selected_enemy) render_army_markers(&battlefield.enemy_tables, battlefield.battalion_size, selected_battalion, selected_battalion + 1, 220, 50, 50);
        else render_army_markers(&battlefield.player_tables, battlefield.battalion_size, selected_battalion, selected_battalion + 1, 60, 200, 60);
    }

    unit_table_render(&battlefield.player_tables, battlefield.battalion_count / 2, battlefield.battalion_size);
    unit_table_render(&battlefield.enemy_tables, battlefield.battalion_count / 2, battlefield.battalion_size);

    for (unsigned int i = 0; i < battlefield.battalion_count / 2; i++) {

        general_table_render(&battlefield.player_tables, i);
        general_table_render(&battlefield.enemy_tables, i);

    }

    battlefield_scenery_render_foreground(renderer);

    projectile_render();

    battlefield_hud_render(&battlefield.player_tables, &battlefield.enemy_tables);
    battle_controls_render();
    battle_countdown_render();

    /*Battalion *battalions = armies->army->battalions;
    unsigned int unit_count = battalions->unit_count;
    for (unsigned int i = 0; i < armies->total_battalion_count; i++) {
        
        Unit *unit = battalions[i].unit;
        General *general = armies->army->general;
        if (unit == NULL) {
            fprintf(stderr, "unit is NULL\n");
            exit(EXIT_FAILURE);
        }

        SDL_Rect general_render = {
            (signed int)general[i].positionX,
            (signed int)general[i].positionY,
            (signed int)general[i].dimensionX,
            (signed int)general[i].dimensionY};
        camera_world_to_screen(&general_render);
        SDL_SetRenderDrawColor(renderer, general[i].R_color, general[i].G_color, general[i].B_color, general[i].Alpha);
        SDL_RenderFillRect(renderer, &general_render);

        for (unsigned int j = 0; j < unit_count; j++) {

            SDL_Rect unit_render = {
                (signed int)unit[j].positionX,
                (signed int)unit[j].positionY,
                (signed int)unit[j].dimensionX,
                (signed int)unit[j].dimensionY};
            camera_world_to_screen(&unit_render);
            SDL_SetRenderDrawColor(renderer, battalions[i].R_Color, battalions[i].G_Color, battalions[i].B_Color, battalions[i].Alpha);
            SDL_RenderFillRect(renderer, &unit_render);

        }

    }*/

    SDL_Rect hp_bar = { 28, 28, player->max_hp + 4, 19 };
    SDL_SetRenderDrawColor(renderer, 204, 204, 255, 255);
    SDL_RenderFillRect(renderer, &hp_bar);
    
    SDL_Rect hp_empty_bar = { 30, 30, player->max_hp, 15 };
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderFillRect(renderer, &hp_empty_bar);

    SDL_Rect hp = { 30, 30, player->current_hp, 15 };
    SDL_SetRenderDrawColor(renderer, 255, 0, 0, 255);
    SDL_RenderFillRect(renderer, &hp);

    SDL_Rect st_bar = { 28, 50, player->max_st + 4, 19 };
    SDL_SetRenderDrawColor(renderer, 204, 204, 255, 255);
    SDL_RenderFillRect(renderer, &st_bar);

    SDL_Rect st_empty_bar = { 30, 52, player->max_st, 15 };
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderFillRect(renderer, &st_empty_bar);

    SDL_Rect st = { 30, 52, player->current_st, 15 };
    SDL_SetRenderDrawColor(renderer, 102, 255, 51, 255);
    SDL_RenderFillRect(renderer, &st);

    //render_generals();
    //render_units();

    /*if (show_quads) {
        Unit *unit = battalions->unit;
        GameState *game = engine.game;
        renderQuadrants(unit, game, renderer);
    }*/

}

void battlefield_destroy(void) {

    battlefield_scenery_destroy();
    memory_arena_reset_to_address(data_baking_end_pointer());
    
}

void battlefield_apply_orders(void) {

    unsigned int battalion_count = battlefield.battalion_count / 2;

    order_buffer_apply(&order_buffer_base_ptr->army[ORDER_BUFFER_PLAYER], &battlefield.player_tables, battalion_count, engine.map);
    order_buffer_apply(&order_buffer_base_ptr->army[ORDER_BUFFER_ENEMY], &battlefield.enemy_tables, battalion_count, engine.map);
    cavalry_impact_hold_orders(&battlefield.player_tables, battalion_count);
    cavalry_impact_hold_orders(&battlefield.enemy_tables, battalion_count);

}

static Armies *load_armies_onto_battlefield(GeneralPayload **general_payload, unsigned int armies_count, unsigned int battalion_size) {

    init_armies_memory_arena(general_payload, armies_count, battalion_size);
    
    Armies *armies = load_armies_into_arena(general_payload, armies_count, battalion_size);
    
    for (unsigned int i = 0; i < armies_count; i++) {

        free(general_payload[i]->general_and_pos);
        general_payload[i]->general_and_pos = NULL;

    }

    return armies;

}

/*static _Bool is_battle_over(Table *player_tables, Table *enemy_tables, unsigned int battalion_count) {

    unsigned int player_battalion_not_present_count = 0;
    unsigned int enemy_battalion_not_present_count = 0;
    for (unsigned int i = 0; i < battalion_count; i++) {

        player_battalion_not_present_count += !player_tables->battalion_tables.friendly_dynamic.is_present[i];
        enemy_battalion_not_present_count += !enemy_tables->battalion_tables.friendly_dynamic.is_present[i];

    }

    return ((player_battalion_not_present_count == battalion_count) || (enemy_battalion_not_present_count == battalion_count));

}*/

static void update_balance_of_power(Table *player_tables, Table *enemy_tables, unsigned int battalion_count, unsigned int battalion_size, signed int *balance_of_power) {

    const float player_hp = army_health_on_field(player_tables, battalion_count, battalion_size);
    const float enemy_hp = army_health_on_field(enemy_tables, battalion_count, battalion_size);

    float total_hp = player_hp + enemy_hp;
    float balance = 0.0f;

    if (total_hp > 0.0f) {
        float player_share = player_hp / total_hp;
        balance = (0.5f - player_share) * (10.0f / 0.3f);

        if (balance < -10.0f) balance = -10.0f;
        if (balance >  10.0f) balance =  10.0f;
    }

    *balance_of_power = balance;

}

/*static void render_generals(void) {
    
    for (unsigned int h = 0; h < engine.armies->armies_count; h++) {

        General *general = engine.armies->army[h].general;
        unsigned int general_count = engine.armies->army[h].general_count;
        for (unsigned int i = 0; i < general_count; i++) {

            AnimationState *anim = &general[i].anim;
            SpriteInfo *spr = &general[i].sprite;

            enum Animation animation = anim->animation;
            enum Sprites type = spr->type;
            
            Sprite *sprite = &engine.sprite_pack->sprite[type][animation];

            signed int png_width = sprite->width;
            signed int png_height = sprite->height;
            signed int sprite_frame_width = png_width / sprite->frames_count;
            signed int sprite_frame_height = png_height;

            SDL_Rect sprite_slice = {
                (sprite_frame_width * anim->current_frame),
                0,
                sprite_frame_width,
                sprite_frame_height
            };

            SDL_Rect sprite_position = {
                (signed int)general[i].positionX,
                (signed int)general[i].positionY,
                (signed int)sprite_frame_width,
                (signed int)sprite_frame_height
            };
            
            camera_world_to_screen(&sprite_position);

            const SDL_Rect *rect1 = &sprite_slice;
            const SDL_Rect *rect2 = &sprite_position;

            SDL_Renderer *renderer = engine.renderer;
            SDL_Texture *texture = sprite->texture;
            if (h == 0) {
            
                SDL_RenderCopy(renderer, texture, rect1, rect2);

            } else if (h == 1) {

                SDL_RenderCopyEx(renderer, texture, rect1, rect2, 0, NULL, SDL_FLIP_HORIZONTAL);

            }
        
        }

    }

}
static void render_units(void) {
    
    for (unsigned int h = 0; h < engine.armies->armies_count; h++) {

        Unit *unit = engine.armies->army[h].general->battalions->unit;
        unsigned int battalion_size = engine.armies->army[h].general->battalions->unit_count;
        unsigned int battalion_count =  engine.armies->army[h].battalion_count;
        for (unsigned int i = 0; i < battalion_count * battalion_size; i++) {

            AnimationState *anim = &unit[i].anim;
            SpriteInfo *spr = &unit[i].sprite;

            enum Animation animation = anim->animation;
            enum Sprites type = spr->type;
            
            Sprite *sprite = &engine.sprite_pack->sprite[type][animation];

            signed int png_width = sprite->width;
            signed int png_height = sprite->height;
            signed int sprite_frame_width = png_width / sprite->frames_count;
            signed int sprite_frame_height = png_height;

            SDL_Rect sprite_slice = {
                (sprite_frame_width * anim->current_frame),
                0,
                sprite_frame_width,
                sprite_frame_height
            };

            SDL_Rect sprite_position = {
                (signed int)unit[i].positionX,
                (signed int)unit[i].positionY,
                (signed int)sprite_frame_width,
                (signed int)sprite_frame_height
            };
            
            camera_world_to_screen(&sprite_position);

            const SDL_Rect *rect1 = &sprite_slice;
            const SDL_Rect *rect2 = &sprite_position;

            SDL_Renderer *renderer = engine.renderer;
            SDL_Texture *texture = sprite->texture;
            if (h == 0) {
                
                SDL_RenderCopy(renderer, texture, rect1, rect2);

            } else if (h == 1) {

                SDL_RenderCopyEx(renderer, texture, rect1, rect2, 0, NULL, SDL_FLIP_HORIZONTAL);

            }
        
        }

    }

}*/

static SDL_Texture *create_army_marker_texture(SDL_Renderer *renderer) {

    const int width = 64;
    const int height = 32;

    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_RGBA32);
    if (surface == NULL) {
        SDL_Log("marker surface failed: %s", SDL_GetError());
        return NULL;
    }

    SDL_LockSurface(surface);

    Uint32 *pixels = (Uint32 *)surface->pixels;
    const int pitch = surface->pitch / 4;
    const float radius_x = width / 2.0f;
    const float radius_y = height / 2.0f;

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {

            const float dx = (x + 0.5f - radius_x) / radius_x;
            const float dy = (y + 0.5f - radius_y) / radius_y;
            const float d = dx * dx + dy * dy;

            Uint8 alpha = 0;
            if (d <= 0.8f) alpha = 255;
            else if (d <= 1.0f) alpha = (Uint8)((1.0f - d) / 0.2f * 255.0f);

            pixels[y * pitch + x] = SDL_MapRGBA(surface->format, 255, 255, 255, alpha);

        }
    }

    SDL_UnlockSurface(surface);

    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);

    if (texture == NULL) {
        SDL_Log("marker texture failed: %s", SDL_GetError());
        return NULL;
    }

    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);

    return texture;

}

static void render_army_markers(Table *tables, unsigned int battalion_size, unsigned int first_battalion, unsigned int last_battalion, Uint8 r, Uint8 g, Uint8 b) {

    SDL_Renderer *renderer = engine.renderer;

    SDL_SetTextureColorMod(army_marker_texture, r, g, b);
    SDL_SetTextureAlphaMod(army_marker_texture, MARKER_ALPHA);

    for (unsigned int i = first_battalion * battalion_size; i < last_battalion * battalion_size; i++) {

        if (!tables->unit_tables.friendly_dynamic.is_present[i]) continue;

        const enum BattalionType battalion_type = tables->battalion_tables.friendly_static.battalion_type[i / battalion_size];
        const enum Sprites sprite_type = get_battalion_spreadsheet(battalion_type).sprite_type;
        const enum Animation anim_type = tables->unit_tables.friendly_dynamic.animation[i];
        const Sprite *sprite = &engine.sprite_pack->sprite[sprite_type][anim_type];
        if (sprite->frames_count == 0) continue;

        const int frame_width = sprite->width / sprite->frames_count;
        const int frame_height = sprite->height;
        const float x = tables->unit_tables.friendly_dynamic.x[i];
        const float y = tables->unit_tables.friendly_dynamic.y[i];

        SDL_Rect marker = {
            (int)x + frame_width / 2 - UNIT_MARKER_W / 2,
            (int)y + frame_height - UNIT_MARKER_H / 2 - MARKER_FOOT_OFFSET,
            UNIT_MARKER_W,
            UNIT_MARKER_H
        };
        camera_world_to_screen(&marker);
        SDL_RenderCopy(renderer, army_marker_texture, NULL, &marker);

    }

    for (unsigned int i = first_battalion; i < last_battalion; i++) {

        if (!tables->general_tables.friendly_dynamic.is_present[i]) continue;

        const enum Sprites sprite_type = tables->general_tables.friendly_static.sprite_type[i];
        const enum Animation anim_type = tables->general_tables.friendly_dynamic.animation[i];
        const Sprite *sprite = &engine.sprite_pack->sprite[sprite_type][anim_type];
        if (sprite->frames_count == 0) continue;

        const int frame_width = sprite->width / sprite->frames_count;
        const int frame_height = sprite->height;
        const float x = tables->general_tables.friendly_dynamic.x[i];
        const float y = tables->general_tables.friendly_dynamic.y[i];

        SDL_Rect marker = {
            (int)x + frame_width / 2 - GENERAL_MARKER_W / 2,
            (int)y + frame_height - GENERAL_MARKER_H / 2 - MARKER_FOOT_OFFSET,
            GENERAL_MARKER_W,
            GENERAL_MARKER_H
        };
        camera_world_to_screen(&marker);
        SDL_RenderCopy(renderer, army_marker_texture, NULL, &marker);

    }

    SDL_SetTextureColorMod(army_marker_texture, 255, 255, 255);
    SDL_SetTextureAlphaMod(army_marker_texture, 255);

}