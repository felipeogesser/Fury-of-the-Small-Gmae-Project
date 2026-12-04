#include "battleplan.h"
#include "localization.h"
#include "battle_launch.h"
#include "battleplan_internal.h"
#include "battleplan_battlefield_handoff.h"
#include "animation.h"
#include "animation_internal.h"
#include "baking.h"
#include "battleplan_inspect.h"
#include "battleplan_scenery.h"
#include "contract.h"
#include "contract_types.h"
#include "deployment_loader.h"
#include "engine_internal.h"
#include "game_state_internal.h"
#include "general_internal.h" // very close at remvoing include. only general->render and general.anim/spite depend on it
#include "inventory.h"
#include "inventory_internal.h" // dependency: engine.inventory->general_count
#include "json_parser.h"
#include "letter.h"
#include "letter_types.h"
#include "maps.h"
#include "maps_internal.h" // dependency: engine.map->mapSizeX/Y
#include "memory_arena.h"
#include "rng.h"
#include "scene_handler.h"
#include "scenes.h"
#include "sprites.h"
#include "sprites_internal.h"
#include "stage_enemy.h"
#include "ui.h"
#include "window_settings.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <math.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

enum Origin {
    NO_ORIGIN = -1,
    GRID,
    RESERVES
};

typedef struct DragPayload {

    General *general;
    enum Origin origin;
    signed int grid_cell_x;
    signed int grid_cell_y;

} DragPayload;

DragPayload drag_payload = {0};

// private prototypes
static void booleans_init(void);
static void variables_init(void);
//static void enemy_board_init(void);
static void set_reserve_slot_generals_index(General *general);
static void set_minimal_general_sprite_and_animation_data(General *general, unsigned int general_count);
static void handle_mouse_left_button(float dt);
static signed int check_if_dragging_general_out_of_grid(signed int x, signed int y);
static void check_if_dragging_general_out_of_reserves(signed int x, signed int y);
static void on_mouse_left_click(void);
static void on_left_mouse_release(void);
static void clear_payload(DragPayload *payload);
static void battleplan_render_deployment_area(SDL_Renderer *renderer);
static void render_board_grid(SDL_Rect area, SDL_Color ink);
static void render_board_headers(void);
static void render_count_notice(void);
static void render_reserves(SDL_Renderer *renderer);
static _Bool is_point_inside(signed int x, signed int y, SDL_Rect rect);
static signed int reserves_visible_count(void);
static signed int reserves_max_scroll(void);
static signed int reserves_clamped_scroll(signed int scroll);
static SDL_Rect reserves_slot_rect(signed int visible_index);
static General *reserves_general_at(signed int x, signed int y);
static void render_grid_generals(SDL_Renderer *renderer);
static void render_enemy_grid_generals(SDL_Renderer *renderer);
static void render_dragged_general(SDL_Renderer *renderer);
static void place_general_on_grid(General **grid_cell, General **general_to_place);
static void swap_generals(General **general_in_grid, DragPayload *payload);
static void insert_general_into_reserves(General **general_to_insert);
static GeneralPayload *save_battleplan_placement(General *(*batt_grid)[GRID_DIMENSION_Y], unsigned int general_count, _Bool is_enemy_army);
static _Bool grid_is_empty(void);
static _Bool grids_has_same_general_count(void);
static Position battleplan_calculate_general_position(General *general, unsigned int x, unsigned int y, _Bool is_enemy_army);
static void send_battleplan_placement_to_battlefield(GeneralPayload *general_payload);
static void start_battle(void);

static Battleplan battleplan = {0};





static _Bool left_mouse_pressed = false;
static _Bool holding_mouse = false;
static _Bool is_panning_reserves = false;
static _Bool dragging_general = false;
static _Bool is_general_released_inside_deploy_area = false;
static _Bool is_general_released_inside_reserves = false;
static _Bool try_once = true;
static _Bool general_placement_valid = false;
static _Bool button_main_menu_clicked = false;
static _Bool button_init_battle_clicked = false;
static _Bool auto_start_battle_pending = false;
static _Bool is_exit_locked = false;
static UiButton back_button = {0};
static UiButton start_button = {0};

static float press_held_seconds = 0.0f;
static _Bool pickup_attempted = false;
static signed int press_x = 0;
static signed int press_y = 0;
static signed int press_reserves_scroll = 0;

static signed int mouse_x = 0;
static signed int mouse_y = 0;
static float mouse_dragging_origin_x = 0.0f;

#define HOLD_TO_DRAG_SECONDS 0.17f
#define DRAG_START_DISTANCE 8

#define COUNT_SHAKE_DURATION 0.55f
#define COUNT_SHAKE_AMPLITUDE 12.0f
#define COUNT_SHAKE_FREQUENCY 55.0f
#define COUNT_NOTICE_DURATION 2.4f
#define COUNT_NOTICE_FADE_IN 0.15f
#define COUNT_NOTICE_FADE_OUT 0.7f

static float count_shake_time = 0.0f;
static float count_notice_time = 0.0f;

static signed int const window_edge_padding_x = 150;
static signed int const window_edge_padding_y = 100;
static signed int const grid_cell_width_y = (signed int)(WINDOW_SIZE_Y - 300) / GRID_DIMENSION_Y;
static signed int const grid_cell_width_x = grid_cell_width_y + 20;

static SDL_Rect deployment_area = {
    window_edge_padding_x,
    window_edge_padding_y,
    grid_cell_width_x * GRID_DIMENSION_X,
    grid_cell_width_y * GRID_DIMENSION_Y
};

static SDL_Rect enemy_deployment_area = {
    (signed int)WINDOW_SIZE_X - window_edge_padding_x - GRID_DIMENSION_X * grid_cell_width_x,
    window_edge_padding_y,
    grid_cell_width_x * GRID_DIMENSION_X,
    grid_cell_width_y * GRID_DIMENSION_Y
};

static ReserveSlot reserve_slot[INVENTORY_CAPACITY];

#define GENERAL_SCREEN_WIDTH 100
#define GENERAL_SCREEN_HEIGHT 100

#define RESERVES_TOP 815
#define RESERVES_SIDE_WIDTH 320
#define RESERVES_INNER_PADDING 25
#define RESERVES_SLOT_TOP (RESERVES_TOP + 50)
#define RESERVES_SPACING (GENERAL_SCREEN_WIDTH + 50)
#define RESERVES_BUTTON_HEIGHT 68

static const SDL_Rect reserves_bar = {
    0,
    RESERVES_TOP,
    (signed int)WINDOW_SIZE_X,
    (signed int)WINDOW_SIZE_Y - RESERVES_TOP
};

static const SDL_Rect reserves_view = {
    RESERVES_SIDE_WIDTH,
    RESERVES_TOP,
    (signed int)WINDOW_SIZE_X - 2 * RESERVES_SIDE_WIDTH,
    (signed int)WINDOW_SIZE_Y - RESERVES_TOP
};

static signed int reserves_scroll = 0;

void battleplan_init(void) {

    //load_sprites_into_memory();
    booleans_init();
    variables_init();
    animation_init();
    battleplan_inspect_reset();

    SDL_Renderer *renderer = engine.renderer;

    engine.battleplan = &battleplan;
    
    battleplan.player_inventory_general = NULL;
    battleplan.stage_enemy_general = NULL;
    for (unsigned int i = 0; i < GRID_DIMENSION_X; i++) {
        for (unsigned int j = 0; j < GRID_DIMENSION_Y; j++) {
            battleplan.player_board.grid[i][j] = NULL;
            battleplan.enemy_board.grid[i][j] = NULL;
        }
    }
    battleplan.player_board.general_count = 0;
    battleplan.enemy_board.general_count = 0;

    battleplan.background.r = 130;
    battleplan.background.g = 43;
    battleplan.background.b = 95;
    battleplan.background.a = 255;

    const signed int button_y = RESERVES_TOP + (reserves_bar.h - RESERVES_BUTTON_HEIGHT) / 2;
    back_button = ui_button(RESERVES_SIDE_WIDTH / 2, button_y, 240, RESERVES_BUTTON_HEIGHT, localized(TEXT_BACK), true);
    start_button = ui_button((signed int)WINDOW_SIZE_X - RESERVES_SIDE_WIDTH / 2, button_y, 280, RESERVES_BUTTON_HEIGHT, localized(TEXT_START_BATTLE), true);

    if (!engine.has_program_been_initialized_with_ai_bypass) {

        clear_payload(&drag_payload);
        battleplan.player_inventory_general = inventory_init();
        set_reserve_slot_generals_index(battleplan.player_inventory_general);

        stage_enemy_load(&battleplan);

        set_minimal_general_sprite_and_animation_data(battleplan.player_inventory_general, engine.inventory->general_count);
        set_minimal_general_sprite_and_animation_data(battleplan.stage_enemy_general, battleplan.enemy_board.general_count);

        battleplan_scenery_init(renderer);

    } else {

        load_generals_from_csv_deployment_layout_to_player_board(&battleplan, "stages/current.csv");
        load_generals_from_csv_deployment_layout_to_enemy_board(&battleplan, "stages/current.csv");
        set_minimal_general_sprite_and_animation_data(battleplan.player_inventory_general, battleplan.player_board.general_count);
        set_minimal_general_sprite_and_animation_data(battleplan.stage_enemy_general, battleplan.enemy_board.general_count);

        auto_start_battle_pending = true;

    }

}

void battleplan_input(SDL_Event *e) {

    if (battle_launch_is_active()) return;

    back_button.is_enabled = !is_exit_locked;
    if (ui_button_event(&back_button, e)) {
        button_main_menu_clicked = true;
        return;
    }
    if (ui_button_event(&start_button, e)) {
        button_init_battle_clicked = true;
        return;
    }

    if (battleplan_inspect_input(e)) return;

    if (e->type == SDL_MOUSEMOTION) {

        mouse_x = e->motion.x;
        mouse_y = e->motion.y;

    } else if (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) {

        mouse_x = e->button.x;
        mouse_y = e->button.y;

    }

    if (e->type == SDL_MOUSEBUTTONDOWN &&
        e->button.button == SDL_BUTTON_LEFT) {

        on_mouse_left_click();

    }

    if (e->type == SDL_MOUSEBUTTONUP &&
        e->button.button == SDL_BUTTON_LEFT) {

        on_left_mouse_release();

    }

}

void battleplan_update(float dt) {

    if (auto_start_battle_pending) {

        auto_start_battle_pending = false;

        if (grid_is_empty() == false && grids_has_same_general_count() == true) {
            start_battle();
            return;
        }

        fprintf(stderr, "training deployment layout is invalid\n");
        exit(EXIT_FAILURE);

    }

    if (battle_launch_is_active()) {

        if (battle_launch_advance()) start_battle();
        return;

    }

    if (button_main_menu_clicked) {

        button_main_menu_clicked = false;
        scene_switch(STAGE_MAP);
        return;

    }

    if (button_init_battle_clicked) {

        button_init_battle_clicked = false;

        if (grid_is_empty() == false && grids_has_same_general_count() == true) {
            battle_launch_begin();
            return;
        }

        count_shake_time = COUNT_SHAKE_DURATION;
        count_notice_time = COUNT_NOTICE_DURATION;

    }

    if (count_shake_time > 0.0f) count_shake_time = fmaxf(count_shake_time - dt, 0.0f);
    if (count_notice_time > 0.0f) count_notice_time = fmaxf(count_notice_time - dt, 0.0f);

    handle_mouse_left_button(dt);
    reserves_scroll = reserves_clamped_scroll(reserves_scroll);

    //(void)animation_tick();

    if (!engine.has_program_been_initialized_with_ai_bypass) {
        animation_update(
            battleplan.player_inventory_general,
            sizeof(General),
            engine.inventory->general_count,
            general_field_table,
            G_ANIM_FIELD,
            G_SPRITE_FIELD
        );
    }

    void *general = battleplan.stage_enemy_general;
        animation_update(
        general,
        sizeof(General),
        battleplan.enemy_board.general_count,
        general_field_table,
        G_ANIM_FIELD,
        G_SPRITE_FIELD
    );

}

void battleplan_render(void) {

    if (battle_launch_is_loading()) return;

    SDL_Renderer *renderer = engine.renderer;

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    if (!battleplan_scenery_render(renderer)) {

        SDL_Rect battleplan_background = {0, 0, WINDOW_SIZE_X, WINDOW_SIZE_Y};
        SDL_SetRenderDrawColor(
            renderer,
            battleplan.background.r,
            battleplan.background.g,
            battleplan.background.b,
            battleplan.background.a
        );
        SDL_RenderFillRect(renderer, &battleplan_background);

    }

    battleplan_render_deployment_area(renderer);
    render_board_headers();
    render_reserves(renderer);
    back_button.is_enabled = !is_exit_locked;
    ui_button_render(&back_button);
    ui_button_render(&start_button);


    if (drag_payload.general != NULL) {

        render_dragged_general(renderer);

    }

    battleplan_inspect_render();

    render_count_notice();

    //SDL_RenderPresent(renderer);

}

void battleplan_destroy(void) {
    
    //if (battleplan.player_inventory_general != NULL) free(battleplan.player_inventory_general);
    //if (battleplan.stage_enemy_general != NULL) free(battleplan.stage_enemy_general);
    
    battleplan_scenery_destroy();

    for (unsigned int i = 0; i < GRID_DIMENSION_X; i++) {
        
        for (unsigned int j = 0; j < GRID_DIMENSION_Y; j++ ) {

            battleplan.player_board.grid[i][j] = NULL;
            battleplan.enemy_board.grid[i][j] = NULL;

        }

    }

    memory_arena_reset_to_address(data_baking_end_pointer());

}

static void booleans_init(void) {

    left_mouse_pressed = false;
    holding_mouse = false;
    is_panning_reserves = false;
    dragging_general = false;
    is_general_released_inside_deploy_area = false;
    is_general_released_inside_reserves = false;
    try_once = true;
    general_placement_valid = false;
    button_main_menu_clicked = false;
    button_init_battle_clicked = false;
    auto_start_battle_pending = false;
    battle_launch_cancel();
    
}

static void variables_init(void) {

    press_held_seconds = 0.0f;
    pickup_attempted = false;
    press_x = 0;
    press_y = 0;
    press_reserves_scroll = 0;
    mouse_x = 0;
    mouse_y = 0;
    mouse_dragging_origin_x = 0.0f;
    reserves_scroll = 0;
    count_shake_time = 0.0f;
    count_notice_time = 0.0f;

    ReserveSlot empty_reserve_slot = {
        NULL, 0, 0, 0, 0
    };
    for (unsigned int i = 0; i < INVENTORY_CAPACITY; i++) {
        reserve_slot[i] = empty_reserve_slot;
    }

}

static void start_battle(void) {

    Padding padding = {
        .left = 100,
        .right = 100,
        .top = 50,
        .bottom = 50,
        .in_between_armies = 1000
    };
    unsigned int dimension_x = GRID_DIMENSION_X;
    unsigned int dimension_y = GRID_DIMENSION_Y;
    unsigned int map_size_x = padding.left + 48 * 10 * dimension_x * 2 + padding.right;
    unsigned int map_size_y = padding.top + 48 * 10 * dimension_y + padding.bottom;
    engine.map = map_init(map_size_x, map_size_y, &padding);

    GeneralPayload *general_payload = save_battleplan_placement(battleplan.player_board.grid, battleplan.player_board.general_count, false);
    GeneralPayload *enemy_general_payload = save_battleplan_placement(battleplan.enemy_board.grid, battleplan.enemy_board.general_count, true);
    send_battleplan_placement_to_battlefield(general_payload);
    send_battleplan_placement_to_battlefield(enemy_general_payload);

    scene_switch(BATTLEFIELD);

}

/*static void enemy_board_init(void) {

    #define OBJ_COUNT 5
    // this value will later come from mission or tutorial specifications indicating how many general enemies there are on that particular fight

    battleplan.enemy_board = (EnemyBoard){
        .general_count = OBJ_COUNT,
        .occupied_grid_slot = {
            0, 0, 0, 0, 0,
            1, 0, 0, 0, 0,
            1, 0, 0, 0, 0,
            1, 1, 0, 0, 0,
            1, 0, 0, 0, 0,
            0, 0, 0, 0, 0
        }
    };
    #undef OBJ_COUNT

    General *general = get_json_file_data(
        "data/tutorial.json",
        battleplan.enemy_board.general_count,
        "generals",
        sizeof_General,
        general_field_table,
        22,
        "id",
        "rarity",
        "hp",
        "vigour",
        "base_meele_attack",
        "base_meele_defense",
        "armor",
        "attack_speed",
        "general_type",
        "battalion_type",
        "units_type",
        "animation",
        "sprite_type",
        "sprite",
        "base_strength",
        "range",
        "charge_bonus",
        "is_shielded",
        "is_ranged",
        "is_large",
        "is_armor_piercing",
        "is_anti_large"
    );

    battleplan.enemy_board.general = general;

    unsigned int idx = 0;
    for (unsigned int j = 0; j < GRID_DIMENSION_Y; j++) {
        
        for (unsigned int i = 0; i < GRID_DIMENSION_X; i++) {
        
            if (battleplan.enemy_board.occupied_grid_slot[j * GRID_DIMENSION_X + i] == 1) {

                battleplan.enemy_board.grid[i][j] = &general[idx++];

            }

        }

    }

}*/

static void on_mouse_left_click(void) {

    left_mouse_pressed = true;
    press_x = mouse_x;
    press_y = mouse_y;
    press_reserves_scroll = reserves_scroll;
    press_held_seconds = 0.0f;
    pickup_attempted = false;

}

static void on_left_mouse_release(void) {

    left_mouse_pressed = false;
    holding_mouse = false;
    is_panning_reserves = false;
    try_once = true;
    mouse_dragging_origin_x = 0;
    press_held_seconds = 0.0f;
    pickup_attempted = false;

    if (dragging_general) {

        dragging_general = false;

        is_general_released_inside_deploy_area =
            mouse_x >= deployment_area.x &&
            mouse_x <  deployment_area.x + deployment_area.w &&
            mouse_y >= deployment_area.y &&
            mouse_y <  deployment_area.y + deployment_area.h;

        is_general_released_inside_reserves = is_point_inside(mouse_x, mouse_y, reserves_bar);

        general_placement_valid =
            is_general_released_inside_deploy_area ||
            is_general_released_inside_reserves;

    }

}

static void handle_mouse_left_button(float dt) {

    if (left_mouse_pressed) {

        if (try_once) {

            mouse_dragging_origin_x = (float)(press_x + press_reserves_scroll);
            is_panning_reserves = is_point_inside(press_x, press_y, reserves_view) && reserves_max_scroll() > 0;
            try_once = false;

        }

        const signed int dx = mouse_x - press_x;
        const signed int dy = mouse_y - press_y;
        const _Bool moved = dx * dx + dy * dy >= DRAG_START_DISTANCE * DRAG_START_DISTANCE;
        const _Bool moved_vertically = moved && abs(dy) > abs(dx);

        if (is_panning_reserves && !dragging_general && !moved_vertically) {

            reserves_scroll = reserves_clamped_scroll((signed int)mouse_dragging_origin_x - mouse_x);

        }

        press_held_seconds += dt;
        const _Bool held_long_enough = press_held_seconds >= HOLD_TO_DRAG_SECONDS;
        const _Bool dragged_away = moved && (!is_panning_reserves || moved_vertically);

        if (!pickup_attempted && (held_long_enough || dragged_away)) {

            pickup_attempted = true;
            holding_mouse = true;

            signed int pick_x = mouse_x;
            signed int pick_y = mouse_y;
            if (dragged_away) {
                pick_x = press_x;
                pick_y = press_y;
                if (is_panning_reserves) reserves_scroll = press_reserves_scroll;
            }

            if (check_if_dragging_general_out_of_grid(pick_x, pick_y) == -1) {
                check_if_dragging_general_out_of_reserves(pick_x, pick_y);
            }

        }

    }

    // release

    if (!left_mouse_pressed) {

        if (general_placement_valid) {
            
            general_placement_valid = false;

            if (is_general_released_inside_deploy_area) {

                is_general_released_inside_deploy_area = false;

                signed int column = floor((mouse_x - window_edge_padding_x) / grid_cell_width_x);
                signed int row = floor((mouse_y - window_edge_padding_y) / grid_cell_width_y);

                if (0 <= column && column < GRID_DIMENSION_X && 0 <= row && row < GRID_DIMENSION_Y) {

                    if (battleplan.player_board.grid[column][row] == NULL) {

                        General **grid_cell = &battleplan.player_board.grid[column][row];
                        General **general_to_place = &drag_payload.general;
                        place_general_on_grid(grid_cell, general_to_place);
                        if (drag_payload.origin == RESERVES) battleplan.player_board.general_count++;

                    } else {

                        General **general_in_grid = &battleplan.player_board.grid[column][row];
                        swap_generals(general_in_grid, &drag_payload);

                    }

                } else {
                    
                    drag_payload.general->render = true;

                }

            } else if (is_general_released_inside_reserves) {
                
                is_general_released_inside_reserves = false;

                if (drag_payload.origin != RESERVES) {
                    
                    signed int x = drag_payload.grid_cell_x;
                    signed int y = drag_payload.grid_cell_y;
                    if (x != -1 && y != -1) {

                        battleplan.player_board.grid[x][y] = NULL;
                        General **general = &drag_payload.general;
                        insert_general_into_reserves(general);
                        battleplan.player_board.general_count--;

                    } else {

                        printf("x = %d, y = %d\n", x, y);
                        fprintf(stderr, "x or y is -1 even though payload origin is from grid\n");
                        exit(EXIT_FAILURE);

                    }

                } else if (drag_payload.origin == RESERVES) {
                    
                    drag_payload.general->render = true;

                }

            } else {

                fprintf(stderr, "logic failure. this branch should not possibly be entered\n");
                exit(EXIT_FAILURE);
            
            }

        } else if (drag_payload.origin == RESERVES) {

            drag_payload.general->render = true;

        }

        clear_payload(&drag_payload);

    }

}

static signed int check_if_dragging_general_out_of_grid(signed int x, signed int y) {

    signed int column = floor((x - window_edge_padding_x) / grid_cell_width_x);
    signed int row = floor((y - window_edge_padding_y) / grid_cell_width_y);

    if (0 <= column && column < GRID_DIMENSION_X && 0 <= row && row < GRID_DIMENSION_Y) {

        if (battleplan.player_board.grid[column][row] != NULL) {

            dragging_general = true;
            drag_payload.general = battleplan.player_board.grid[column][row];
            drag_payload.general->render = false;
            drag_payload.grid_cell_x = column;
            drag_payload.grid_cell_y = row;
            drag_payload.origin = GRID;
            return GRID;

        }

    }

    return -1;

}


static void check_if_dragging_general_out_of_reserves(signed int x, signed int y) {

    General *general = reserves_general_at(x, y);
    if (general == NULL) return;

    dragging_general = true;
    drag_payload.origin = RESERVES;
    drag_payload.general = general;
    drag_payload.general->render = false;
    drag_payload.grid_cell_x = -1;
    drag_payload.grid_cell_y = -1;

}

static void battleplan_render_deployment_area(SDL_Renderer *renderer) {

    render_board_grid(deployment_area, (SDL_Color){70, 52, 30, 255});
    render_board_grid(enemy_deployment_area, (SDL_Color){110, 42, 32, 255});

    render_grid_generals(renderer);
    render_enemy_grid_generals(renderer);

}

static void render_board_grid(SDL_Rect area, SDL_Color ink) {

    ui_fill(area, (SDL_Color){ink.r, ink.g, ink.b, 22});

    const signed int cell_w = area.w / GRID_DIMENSION_X;
    const signed int cell_h = area.h / GRID_DIMENSION_Y;
    const SDL_Color line = {ink.r, ink.g, ink.b, 80};

    for (signed int i = 1; i < GRID_DIMENSION_X; i++) {
        ui_fill((SDL_Rect){area.x + i * cell_w - 1, area.y, 2, area.h}, line);
    }

    for (signed int j = 1; j < GRID_DIMENSION_Y; j++) {
        ui_fill((SDL_Rect){area.x, area.y + j * cell_h - 1, area.w, 2}, line);
    }

    ui_frame((SDL_Rect){area.x - 2, area.y - 2, area.w + 4, area.h + 4}, (SDL_Color){ink.r, ink.g, ink.b, 150}, 3);

}

static void render_board_headers(void) {

    const unsigned int deployed = battleplan.player_board.general_count;
    const unsigned int required = battleplan.enemy_board.general_count;
    const int header_y = deployment_area.y - 88;
    const int header_h = 48;

    const int player_center = deployment_area.x + deployment_area.w / 2;
    const SDL_Rect player_plate = {player_center - 190, header_y, 380, header_h};
    ui_panel(player_plate);

    char count[32];
    snprintf(count, sizeof(count), "%u / %u", deployed, required);
    SDL_Color count_color = deployed == required ? ui_color_success : (deployed > required ? ui_color_danger : ui_color_accent);
    const int text_y = header_y + (header_h - ui_font_height(UI_FONT_BUTTON)) / 2;
    ui_text(UI_FONT_BUTTON, localized(TEXT_GENERALS), player_plate.x + 24, text_y, ui_color_text, UI_ALIGN_LEFT);

    int shake_x = 0;
    if (count_shake_time > 0.0f) {

        const float remaining = count_shake_time / COUNT_SHAKE_DURATION;
        const float t = COUNT_SHAKE_DURATION - count_shake_time;
        shake_x = (int)lroundf(sinf(t * COUNT_SHAKE_FREQUENCY) * COUNT_SHAKE_AMPLITUDE * remaining);
        count_color = ui_color_danger;

    }
    ui_text(UI_FONT_BUTTON, count, player_plate.x + player_plate.w - 24 + shake_x, text_y, count_color, UI_ALIGN_RIGHT);

    const int enemy_center = enemy_deployment_area.x + enemy_deployment_area.w / 2;
    const SDL_Rect enemy_plate = {enemy_center - 190, header_y, 380, header_h};
    ui_panel(enemy_plate);

    char enemy_count[32];
    snprintf(enemy_count, sizeof(enemy_count), "%u", required);
    ui_text(UI_FONT_BUTTON, localized(TEXT_ENEMY_GENERALS), enemy_plate.x + 24, text_y, ui_color_text, UI_ALIGN_LEFT);
    ui_text(UI_FONT_BUTTON, enemy_count, enemy_plate.x + enemy_plate.w - 24, text_y, ui_color_danger, UI_ALIGN_RIGHT);

}

static void render_count_notice(void) {

    if (count_notice_time <= 0.0f) return;

    const float shown = COUNT_NOTICE_DURATION - count_notice_time;
    float opacity = 1.0f;
    if (shown < COUNT_NOTICE_FADE_IN) opacity = shown / COUNT_NOTICE_FADE_IN;
    if (count_notice_time < COUNT_NOTICE_FADE_OUT) opacity = count_notice_time / COUNT_NOTICE_FADE_OUT;
    const Uint8 alpha = (Uint8)lroundf(opacity * 255.0f);
    const float rise = (1.0f - opacity) * 12.0f;

    char title[64];
    char detail[128];
    snprintf(title, sizeof(title), FORMAT_DEPLOY_GENERALS, battleplan.enemy_board.general_count);
    snprintf(detail, sizeof(detail), FORMAT_DEPLOY_REQUIREMENT,
        battleplan.player_board.general_count, battleplan.enemy_board.general_count);

    const int title_h = ui_font_height(UI_FONT_HEADING);
    const int detail_h = ui_font_height(UI_FONT_BODY);
    const int width = (int)fmaxf((float)ui_text_width(UI_FONT_BODY, detail), (float)ui_text_width(UI_FONT_HEADING, title)) + 96;
    const int height = 40 + title_h + 12 + detail_h + 40;
    const SDL_Rect box = {
        WINDOW_SIZE_X / 2 - width / 2,
        WINDOW_SIZE_Y / 2 - height / 2 - (int)rise,
        width,
        height
    };

    ui_fill((SDL_Rect){box.x + 6, box.y + 8, box.w, box.h}, (SDL_Color){0, 0, 0, (Uint8)(90 * opacity)});
    ui_fill(box, (SDL_Color){ui_color_panel.r, ui_color_panel.g, ui_color_panel.b, (Uint8)(ui_color_panel.a * opacity)});
    ui_frame(box, (SDL_Color){ui_color_danger.r, ui_color_danger.g, ui_color_danger.b, alpha}, 2);
    ui_fill((SDL_Rect){box.x, box.y, box.w, 4}, (SDL_Color){ui_color_danger.r, ui_color_danger.g, ui_color_danger.b, alpha});

    const int center_x = box.x + box.w / 2;
    ui_text(UI_FONT_HEADING, title, center_x, box.y + 40, (SDL_Color){ui_color_text.r, ui_color_text.g, ui_color_text.b, alpha}, UI_ALIGN_CENTER);
    ui_text(UI_FONT_BODY, detail, center_x, box.y + 40 + title_h + 12, (SDL_Color){ui_color_muted.r, ui_color_muted.g, ui_color_muted.b, alpha}, UI_ALIGN_CENTER);

}


static _Bool is_point_inside(signed int x, signed int y, SDL_Rect rect) {

    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;

}

static signed int reserves_visible_count(void) {

    if (engine.inventory == NULL) return 0;

    signed int count = 0;
    for (unsigned int i = 0; i < engine.inventory->general_count; i++) {
        if (reserve_slot[i].general != NULL && reserve_slot[i].general->render) count++;
    }
    return count;

}

static signed int reserves_content_width(void) {

    const signed int count = reserves_visible_count();
    return count > 0 ? (count - 1) * RESERVES_SPACING + GENERAL_SCREEN_WIDTH : 0;

}

static signed int reserves_max_scroll(void) {

    const signed int room = reserves_view.w - 2 * RESERVES_INNER_PADDING;
    const signed int overflow = reserves_content_width() - room;
    return overflow > 0 ? overflow : 0;

}

static signed int reserves_clamped_scroll(signed int scroll) {

    const signed int max_scroll = reserves_max_scroll();
    if (scroll < 0) return 0;
    if (scroll > max_scroll) return max_scroll;
    return scroll;

}

static SDL_Rect reserves_slot_rect(signed int visible_index) {

    const signed int first_x = reserves_max_scroll() > 0
        ? reserves_view.x + RESERVES_INNER_PADDING - reserves_scroll
        : reserves_view.x + (reserves_view.w - reserves_content_width()) / 2;
    return (SDL_Rect){first_x + visible_index * RESERVES_SPACING, RESERVES_SLOT_TOP, GENERAL_SCREEN_WIDTH, GENERAL_SCREEN_HEIGHT};

}

static General *reserves_general_at(signed int x, signed int y) {

    if (engine.inventory == NULL || !is_point_inside(x, y, reserves_view)) return NULL;

    signed int visible_index = 0;
    for (unsigned int i = 0; i < engine.inventory->general_count; i++) {

        General *general = reserve_slot[i].general;
        if (general == NULL || !general->render) continue;
        if (is_point_inside(x, y, reserves_slot_rect(visible_index++))) return general;

    }

    return NULL;

}

static void render_reserves(SDL_Renderer *renderer) {

    ui_panel(reserves_bar);
    ui_text(UI_FONT_SMALL, localized(TEXT_RESERVES), reserves_view.x + reserves_view.w / 2, RESERVES_TOP + 12, ui_color_muted, UI_ALIGN_CENTER);

    if (reserves_visible_count() == 0) {
        ui_text(UI_FONT_BODY, localized(TEXT_ALL_GENERALS_DEPLOYED), reserves_view.x + reserves_view.w / 2, RESERVES_SLOT_TOP + 30, ui_color_muted, UI_ALIGN_CENTER);
        return;
    }

    Sprite (*sprites)[ANIMATION_COUNT] = engine.sprite_pack->sprite;
    const SDL_Rect clip = {reserves_view.x, 0, reserves_view.w, (signed int)WINDOW_SIZE_Y};
    SDL_RenderSetClipRect(renderer, &clip);

    signed int visible_index = 0;
    for (unsigned int i = 0; i < engine.inventory->general_count; i++) {

        General *general = reserve_slot[i].general;
        if (general == NULL || !general->render) continue;

        Sprite *sprite = &sprites[general->sprite.type][general->anim.animation];
        const signed int frame_width = sprite->width / sprite->frames_count;
        const SDL_Rect sprite_slice = {frame_width * general->anim.current_frame, 0, frame_width, sprite->height};
        const SDL_Rect slot = reserves_slot_rect(visible_index++);
        const SDL_Rect sprite_position = {
            slot.x - (signed int)(GENERAL_SCREEN_WIDTH * 1.5f),
            slot.y - (signed int)(GENERAL_SCREEN_HEIGHT * 1.5f),
            GENERAL_SCREEN_WIDTH * 4,
            GENERAL_SCREEN_HEIGHT * 4
        };
        SDL_RenderCopy(renderer, sprite->texture, &sprite_slice, &sprite_position);

    }

    SDL_RenderSetClipRect(renderer, NULL);

}

static void render_dragged_general(SDL_Renderer *renderer) {

    General *general = drag_payload.general;

    Sprite *sprite = &engine.sprite_pack->sprite[general->sprite.type][general->anim.animation];
            
    signed int png_width = sprite->width;
    signed int png_height = sprite->height;
    signed int sprite_frame_width = png_width / sprite->frames_count;
    signed int sprite_frame_height = png_height;

    SDL_Rect sprite_slice = {
        (sprite_frame_width * general->anim.current_frame),
        0,
        sprite_frame_width,
        sprite_frame_height
    };

    SDL_Rect sprite_position = {
        (signed int) mouse_x - GENERAL_SCREEN_WIDTH * 1.5f,
        (signed int) mouse_y - GENERAL_SCREEN_HEIGHT * 1.5f,
        (signed int) GENERAL_SCREEN_WIDTH * 4,
        (signed int) GENERAL_SCREEN_HEIGHT * 4
    };

    const SDL_Rect *rect1 = &sprite_slice;
    const SDL_Rect *rect2 = &sprite_position;

    SDL_Texture *texture = sprite->texture;
    SDL_RenderCopy(renderer, texture, rect1, rect2);

}

static void render_grid_generals(SDL_Renderer *renderer) {

    Sprite (*sprites)[ANIMATION_COUNT] = engine.sprite_pack->sprite;

    signed int x = deployment_area.x;
    signed int offset_x = deployment_area.w / GRID_DIMENSION_X;
    signed int y = deployment_area.y;
    signed int offset_y = deployment_area.h / GRID_DIMENSION_Y;
        
    for (signed int i = 0; i < GRID_DIMENSION_X; i++) {

        for (signed int j = 0; j < GRID_DIMENSION_Y; j++) {

            if (battleplan.player_board.grid[i][j] != NULL) {

                General *general = battleplan.player_board.grid[i][j];

                Sprite *sprite = &sprites[general->sprite.type][general->anim.animation];
                        
                signed int png_width = sprite->width;
                signed int png_height = sprite->height;
                signed int sprite_frame_width = png_width / sprite->frames_count;
                signed int sprite_frame_height = png_height;

                SDL_Rect sprite_slice = {
                    (sprite_frame_width * general->anim.current_frame),
                    0,
                    sprite_frame_width,
                    sprite_frame_height
                };

                SDL_Rect sprite_position = {
                    (signed int) x + i * offset_x - (float)grid_cell_width_x * 1.5f,
                    (signed int) y + j * offset_y - (float)grid_cell_width_y * 1.5f,
                    (signed int) grid_cell_width_x * 4,
                    (signed int) grid_cell_width_y * 4
                };

                const SDL_Rect *rect1 = &sprite_slice;
                const SDL_Rect *rect2 = &sprite_position;

                SDL_Texture *texture = sprite->texture;

                signed int g_x = drag_payload.grid_cell_x;
                signed int g_y = drag_payload.grid_cell_y;
                if (i == g_x && j == g_y) {

                    SDL_SetTextureAlphaMod(texture, 128);
                    SDL_RenderCopy(renderer, texture, rect1, rect2);
                    SDL_SetTextureAlphaMod(texture, 255);

                } else {

                    SDL_RenderCopy(renderer, texture, rect1, rect2);

                }

            }

        }

    }

}

static void render_enemy_grid_generals(SDL_Renderer *renderer) {

    Sprite (*sprites)[ANIMATION_COUNT] = engine.sprite_pack->sprite;

    signed int x = enemy_deployment_area.x;
    signed int offset_x = enemy_deployment_area.w / GRID_DIMENSION_X;
    signed int y = enemy_deployment_area.y;
    signed int offset_y = enemy_deployment_area.h / GRID_DIMENSION_Y;
        
    for (signed int i = 0; i < GRID_DIMENSION_X; i++) {

        for (signed int j = 0; j < GRID_DIMENSION_Y; j++) {

            if (battleplan.enemy_board.grid[i][j] != NULL) {

                General *general = battleplan.enemy_board.grid[i][j];
                Sprite *sprite = &sprites[general->sprite.type][general->anim.animation];
                        
                signed int png_width = sprite->width;
                signed int png_height = sprite->height;
                signed int sprite_frame_width = png_width / sprite->frames_count;
                signed int sprite_frame_height = png_height;

                SDL_Rect sprite_slice = {
                    (sprite_frame_width * general->anim.current_frame),
                    0,
                    sprite_frame_width,
                    sprite_frame_height
                };

                SDL_Rect sprite_position = {
                    (signed int) x + i * offset_x - (float)grid_cell_width_x * 1.5f,
                    (signed int) y + j * offset_y - (float)grid_cell_width_y * 1.5f,
                    (signed int) grid_cell_width_x * 4,
                    (signed int) grid_cell_width_y * 4
                };

                const SDL_Rect *rect1 = &sprite_slice;
                const SDL_Rect *rect2 = &sprite_position;

                SDL_Texture *texture = sprite->texture;

                SDL_RenderCopyEx(renderer, texture, rect1, rect2, 0, NULL, SDL_FLIP_HORIZONTAL);

            }

        }

    }

}

static void set_reserve_slot_generals_index(General *general) {

    unsigned int index = 0;
    for (enum Rarity i = 0; i < RARITY_TYPES_COUNT; i++) {

        for (unsigned int j = 0; j < engine.inventory->general_count; j++) {

            if (general[j].rarity == i) {

                reserve_slot[index++].general = &general[j];
            
            }
        
        }

    }

}

static void set_minimal_general_sprite_and_animation_data(General *general, unsigned int general_count) {

    for (unsigned int i = 0; i < general_count; i++) {

        general[i].render = true;
        general[i].anim.animation = IDLE;
        general[i].anim.frames_count = engine.sprite_pack->sprite[general[i].sprite.type][IDLE].frames_count;
        general[i].anim.current_frame = (unsigned char)rng_below(RNG_COSMETIC, general[i].anim.frames_count);

    }

}

static void place_general_on_grid(General **grid_cell, General **general) { // talvez param 2 poderia ser so Gen *, nao **

    *grid_cell = *general;
    
    if (drag_payload.origin == GRID) {
        
        signed int x = drag_payload.grid_cell_x;
        signed int y = drag_payload.grid_cell_y;
        battleplan.player_board.grid[x][y] = NULL;
        
    }

}

static void swap_generals(General **general_in_grid, DragPayload *payload) {

    General **general_to_swap = &payload->general;

    if (payload->origin == RESERVES) {

        insert_general_into_reserves(general_in_grid);
        place_general_on_grid(general_in_grid, general_to_swap);
    
    }

    if (payload->origin == GRID) {

        General *general = *general_in_grid;
        place_general_on_grid(general_in_grid, general_to_swap);

        signed int x = payload->grid_cell_x;
        signed int y = payload->grid_cell_y;
        battleplan.player_board.grid[x][y] = general;

    }

}

static void insert_general_into_reserves(General **general_to_insert) {

    (*general_to_insert)->render = true;
    *general_to_insert = NULL;

}

static void clear_payload(DragPayload *payload) {

    payload->general = NULL;
    payload->grid_cell_x = -1;
    payload->grid_cell_y = -1;
    payload->origin = NO_ORIGIN;

}

static GeneralPayload *save_battleplan_placement(General *(*batt_grid)[GRID_DIMENSION_Y], unsigned int general_count, _Bool is_enemy_army) {

    GeneralPayload *general_payload = calloc(1, sizeof(GeneralPayload));
    general_payload->general_and_pos = calloc(general_count, sizeof(GeneralAndPosition));
    unsigned int idx = 0;
    for (unsigned int i = 0; i < GRID_DIMENSION_X; i++) {

        for (unsigned int j = 0; j < GRID_DIMENSION_Y; j++) {

            if (batt_grid[i][j] != NULL) {
                
                general_payload->general_and_pos[idx].general = *batt_grid[i][j];
                general_payload->general_and_pos[idx].pos = battleplan_calculate_general_position(batt_grid[i][j], i, j, is_enemy_army);
                idx++;
                if (idx == general_count) {
                    
                    general_payload->general_count = idx;
                    return general_payload;

                }

            }

        }

    }

    return NULL;

}

static _Bool grid_is_empty(void) {

    for (signed int i = 0; i < GRID_DIMENSION_X; i++) {

        for (signed int j = 0; j < GRID_DIMENSION_Y; j++) {

            if (battleplan.player_board.grid[i][j] != NULL) {
            
                return false;
            
            }
        
        }
        
    }

    return true;

}

static _Bool grids_has_same_general_count(void) {

    return (battleplan.player_board.general_count == battleplan.enemy_board.general_count);

}

static Position battleplan_calculate_general_position(General *general, unsigned int x, unsigned int y, _Bool is_enemy_army) {

    unsigned int cell_width = (engine.map->mapSizeX / 2 - engine.map->padding.in_between_armies / 2 - engine.map->padding.left) / GRID_DIMENSION_X;
    unsigned int cell_height = (engine.map->mapSizeY - engine.map->padding.bottom - engine.map->padding.top ) / GRID_DIMENSION_Y;

    unsigned int cell_position_x = 0;
    if (is_enemy_army) {
        cell_position_x = engine.map->mapSizeX / 2 + engine.map->padding.in_between_armies / 2 + x * cell_width;
    } else {
        cell_position_x = engine.map->padding.left + x * cell_width;
    }
    unsigned int cell_position_y = engine.map->padding.top + y * cell_height;

    Position pos;
    pos.x = cell_position_x + cell_width / 2;
    pos.y = cell_position_y + cell_height / 2 - engine.sprite_pack->sprite[general->sprite.type][general->anim.animation].height / 2;
    return pos;

}

static void send_battleplan_placement_to_battlefield(GeneralPayload *general_payload) {

    enum Contracts title = SET_ARMY_POSITION;
    void *body = general_payload;
    Contract *contract = contract_set(title, body);

    enum Scene from = BATTLEPLAN;
    enum Scene to = BATTLEFIELD;
    Letter *letter = letter_write(from, to, contract);
    letter_send(letter);

}

SDL_Rect battleplan_area(enum BattleplanArea area) {

    const int header_y = deployment_area.y - 88;
    switch (area) {
        case BATTLEPLAN_AREA_PLAYER_GRID: return deployment_area;
        case BATTLEPLAN_AREA_ENEMY_GRID: return enemy_deployment_area;
        case BATTLEPLAN_AREA_PLAYER_HEADER: return (SDL_Rect){deployment_area.x + deployment_area.w / 2 - 190, header_y, 380, 48};
        case BATTLEPLAN_AREA_ENEMY_HEADER: return (SDL_Rect){enemy_deployment_area.x + enemy_deployment_area.w / 2 - 190, header_y, 380, 48};
        case BATTLEPLAN_AREA_RESERVES: return reserves_bar;
        case BATTLEPLAN_AREA_START_BUTTON: return start_button.rect;
        case BATTLEPLAN_AREA_BACK_BUTTON: return back_button.rect;
        default: return (SDL_Rect){0, 0, 0, 0};
    }

}

unsigned int battleplan_deployed_count(void) {

    return battleplan.player_board.general_count;

}

unsigned int battleplan_required_count(void) {

    return battleplan.enemy_board.general_count;

}

General *battleplan_general_at(int x, int y, _Bool *is_enemy) {

    const signed int column = (signed int)floor((double)(x - deployment_area.x) / grid_cell_width_x);
    const signed int row = (signed int)floor((double)(y - deployment_area.y) / grid_cell_width_y);
    if (0 <= column && column < GRID_DIMENSION_X && 0 <= row && row < GRID_DIMENSION_Y && battleplan.player_board.grid[column][row] != NULL) {
        *is_enemy = false;
        return battleplan.player_board.grid[column][row];
    }

    const signed int enemy_column = (signed int)floor((double)(x - enemy_deployment_area.x) / grid_cell_width_x);
    if (0 <= enemy_column && enemy_column < GRID_DIMENSION_X && 0 <= row && row < GRID_DIMENSION_Y && battleplan.enemy_board.grid[enemy_column][row] != NULL) {
        *is_enemy = true;
        return battleplan.enemy_board.grid[enemy_column][row];
    }

    *is_enemy = false;
    return reserves_general_at(x, y);

}

void battleplan_lock_exit(_Bool is_locked) {

    is_exit_locked = is_locked;

}
