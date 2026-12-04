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
	ai_order.c \
	army_health.c \
	animation.c \
	audio.c \
	aos_soa_transformer.c \
	baking.c \
	battalion.c \
	battalion_policy.c \
	battalion_table.c \
	battalion_table_span.c \
	battle_outcome.c \
	battle_step.c \
	battlefield.c \
	battlefield_grid.c \
	battlefield_hud.c \
	battlefield_pick.c \
	battle_controls.c \
	battle_countdown.c \
	battle_launch.c \
	battleplan_inspect.c \
	battlefield_power_bar.c \
	battlefield_scenery.c \
	cavalry_charge.c \
	friend_steering.c \
	formed_line.c \
	cavalry_impact.c \
	steady_facing.c \
	archer_power.c \
	archer_aim.c \
	unit_facing.c \
	melee_wheel.c \
	charge_momentum.c \
	charge_state.c \
	headless_policy.c \
	battleplan.c \
	battleplan_scenery.c \
	battleplan_grid.c \
	camera.c \
	collision.c \
	combat.c \
	contract.c \
	deployment_loader.c \
	engine.c \
	engine_cleanup.c \
	fatigue.c \
	fatigue_policy.c \
	field_entry.c \
	file_io.c \
	flank.c \
	formation.c \
	game_clock.c \
	game_loop.c \
	game_shutdown.c \
	game_state.c \
	general.c \
	general_table.c \
	health_pool.c \
	ini_parser.c \
	init.c \
	inventory.c \
	json_parser.c \
	letter.c \
	launch_splash.c \
	load_armies.c \
	mailbag.c \
	mailbox.c \
	mailroom.c \
	main.c \
	credits_panel.c \
	main_menu.c \
	maps.c \
	memory_arena.c \
	morale.c \
	morale_policy.c \
	peripherals.c \
	platform_posix.c \
	platform_windows.c \
	player.c \
	player_collision.c \
	position.c \
	projectile.c \
	python_process.c \
	quadrant.c \
	rng.c \
	run.c \
	save.c \
	stage_army.c \
	stage_enemy.c \
	loot.c \
	run_stats.c \
	run_summary.c \
	run_hearts.c \
	loot_reveal.c \
	glossary_panel.c \
	inventory_panel.c \
	general_card.c \
	general_sheet.c \
	game_settings.c \
	save_file.c \
	save_slots.c \
	load_menu.c \
	language_prompt.c \
	localization.c \
	scene_handler.c \
	scenery_paint.c \
	scene_registry.c \
	shared_memory_control.c \
	shared_memory_orders.c \
	spreadsheet.c \
	sprites.c \
	settings_menu.c \
	keybindings.c \
	help_overlay.c \
	stage_map.c \
	starting_army.c \
	stat_sheet.c \
	steering.c \
	table.c \
	threat_policy.c \
	type_tables.c \
	ui.c \
	unit.c \
	unit_collision.c \
	unit_table.c \
	tutorial.c \
	tutorial_dialog.c \
	tutorial_script.c \
	tutorial_script_portuguese.c \
	window.c \

OBJ = $(SRC:.c=.o)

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
	$(CC) -c $< -MMD -MP $(CFLAGS) $(SDLFLAGS)

-include $(OBJ:.o=.d)

clean:
	rm -f $(OBJ) $(OBJ:.o=.d) $(OUT) $(OUT_DEBUG) $(RESOURCE) $(MANIFEST_GUARD)