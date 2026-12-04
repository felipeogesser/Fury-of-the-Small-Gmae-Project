CC = gcc

ifeq ($(OS),Windows_NT)
CFLAGS_RELEASE = -O2
SANITIZE =
PLATFORM_LIBS = -lpthread -Bwindows/override_
RESOURCE = windows/game_res.o
MANIFEST_GUARD = windows/override_default-manifest.o
EXE = .exe
else
ARCH ?= -march=native
CFLAGS_RELEASE = -O2 $(ARCH)
SANITIZE = -fsanitize=address,undefined
PLATFORM_LIBS =
RESOURCE =
MANIFEST_GUARD =
EXE =
endif

CFLAGS_DEBUG = -g3 -O0 \
-Wall -Wextra -Wpedantic \
-Wshadow \
-Wcast-align \
-Wstrict-prototypes \
-Wmissing-prototypes \
-Wdouble-promotion \
-Wformat=2 \
-Wundef \
-Wnull-dereference \
-Wuninitialized \
-Warray-bounds \
-Wimplicit-fallthrough \
-Werror=return-type \
$(SANITIZE) \
-fno-omit-frame-pointer \
-fno-common \
-fstack-protector-strong

SDLFLAGS = $(shell pkg-config --cflags --libs sdl2 SDL2_ttf SDL2_image SDL2_mixer)

SRC = \
	src/ai/ai_order.c \
	src/simulation/army_health.c \
	src/graphics/animation.c \
	src/ui/audio.c \
	src/data/aos_soa_transformer.c \
	src/data/baking.c \
	src/simulation/battalion.c \
	src/simulation/battalion_policy.c \
	src/simulation/battalion_table.c \
	src/simulation/battalion_table_span.c \
	src/battle/battle_outcome.c \
	src/ai/battle_step.c \
	src/battle/battlefield.c \
	src/battle/battlefield_grid.c \
	src/battle/battlefield_hud.c \
	src/battle/battlefield_pick.c \
	src/battle/battle_controls.c \
	src/battle/battle_countdown.c \
	src/battle/battle_launch.c \
	src/battleplan/battleplan_inspect.c \
	src/battle/battlefield_power_bar.c \
	src/battle/battlefield_scenery.c \
	src/simulation/cavalry_charge.c \
	src/simulation/friend_steering.c \
	src/simulation/formed_line.c \
	src/simulation/cavalry_impact.c \
	src/simulation/steady_facing.c \
	src/simulation/archer_power.c \
	src/simulation/archer_aim.c \
	src/simulation/unit_facing.c \
	src/simulation/melee_wheel.c \
	src/simulation/charge_momentum.c \
	src/simulation/charge_state.c \
	src/simulation/headless_policy.c \
	src/battleplan/battleplan.c \
	src/battleplan/battleplan_scenery.c \
	src/battleplan/battleplan_grid.c \
	src/battle/camera.c \
	src/simulation/collision.c \
	src/simulation/combat.c \
	src/core/contract.c \
	src/data/deployment_loader.c \
	src/core/engine.c \
	src/core/engine_cleanup.c \
	src/simulation/fatigue.c \
	src/simulation/fatigue_policy.c \
	src/data/field_entry.c \
	src/platform/file_io.c \
	src/simulation/flank.c \
	src/simulation/formation.c \
	src/core/game_clock.c \
	src/core/game_loop.c \
	src/core/game_shutdown.c \
	src/core/game_state.c \
	src/simulation/general.c \
	src/simulation/general_table.c \
	src/simulation/health_pool.c \
	src/data/ini_parser.c \
	src/core/init.c \
	src/campaign/inventory.c \
	src/data/json_parser.c \
	src/core/letter.c \
	src/ui/launch_splash.c \
	src/data/load_armies.c \
	src/core/mailbag.c \
	src/core/mailbox.c \
	src/core/mailroom.c \
	src/core/main.c \
	src/ui/credits_panel.c \
	src/ui/main_menu.c \
	src/simulation/maps.c \
	src/core/memory_arena.c \
	src/simulation/morale.c \
	src/simulation/morale_policy.c \
	src/core/peripherals.c \
	src/platform/platform_posix.c \
	src/platform/platform_windows.c \
	src/battle/player.c \
	src/battle/player_collision.c \
	src/simulation/position.c \
	src/simulation/projectile.c \
	src/ai/python_process.c \
	src/simulation/quadrant.c \
	src/core/rng.c \
	src/campaign/run.c \
	src/campaign/save.c \
	src/campaign/stage_army.c \
	src/campaign/stage_enemy.c \
	src/campaign/loot.c \
	src/campaign/run_stats.c \
	src/campaign/run_summary.c \
	src/campaign/run_hearts.c \
	src/campaign/loot_reveal.c \
	src/ui/glossary_panel.c \
	src/ui/inventory_panel.c \
	src/ui/general_card.c \
	src/ui/general_sheet.c \
	src/ui/game_settings.c \
	src/campaign/save_file.c \
	src/campaign/save_slots.c \
	src/ui/load_menu.c \
	src/ui/language_prompt.c \
	src/ui/localization.c \
	src/core/scene_handler.c \
	src/graphics/scenery_paint.c \
	src/core/scene_registry.c \
	src/ai/shared_memory_control.c \
	src/ai/shared_memory_orders.c \
	src/data/spreadsheet.c \
	src/graphics/sprites.c \
	src/ui/settings_menu.c \
	src/ui/keybindings.c \
	src/ui/help_overlay.c \
	src/campaign/stage_map.c \
	src/data/starting_army.c \
	src/ui/stat_sheet.c \
	src/simulation/steering.c \
	src/data/table.c \
	src/simulation/threat_policy.c \
	src/data/type_tables.c \
	src/ui/ui.c \
	src/simulation/unit.c \
	src/simulation/unit_collision.c \
	src/simulation/unit_table.c \
	src/tutorial/tutorial.c \
	src/tutorial/tutorial_dialog.c \
	src/tutorial/tutorial_script.c \
	src/tutorial/tutorial_script_portuguese.c \
	src/core/window.c \

OBJ = $(SRC:.c=.o)
INCLUDES = $(addprefix -I,$(sort $(dir $(SRC))))

OUT = game$(EXE)
OUT_DEBUG = game_debug$(EXE)

release: CFLAGS = $(CFLAGS_RELEASE)
release: $(OUT)

debug: CFLAGS = $(CFLAGS_DEBUG)
debug: $(OUT_DEBUG)

$(OUT): $(OBJ) $(RESOURCE) $(MANIFEST_GUARD)
	$(CC) $(OBJ) $(RESOURCE) $(CFLAGS) $(SDLFLAGS) -lm $(PLATFORM_LIBS) $(EXTRA_LDFLAGS) -o $(OUT)

$(OUT_DEBUG): $(OBJ) $(RESOURCE) $(MANIFEST_GUARD)
	$(CC) $(OBJ) $(RESOURCE) $(CFLAGS) $(SDLFLAGS) -lm $(PLATFORM_LIBS) -o $(OUT_DEBUG)

windows/override_default-manifest.o: windows/no_default_manifest.c
	$(CC) -c windows/no_default_manifest.c -o windows/override_default-manifest.o

windows/game_res.o: windows/game.rc windows/game.manifest windows/icon.ico
	windres --include-dir windows windows/game.rc -O coff -o windows/game_res.o

%.o: %.c
	$(CC) -c $< -o $@ -MMD -MP $(CFLAGS) $(INCLUDES) $(SDLFLAGS)

-include $(OBJ:.o=.d)

clean:
	rm -f $(OBJ) $(OBJ:.o=.d) $(OUT) $(OUT_DEBUG) $(RESOURCE) $(MANIFEST_GUARD)