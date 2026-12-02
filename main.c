#include "game_loop.h"
#include "game_shutdown.h"
#include "init.h"
#include "platform.h"
#include <SDL2/SDL.h>
#include <string.h>
#include <stdbool.h>
#include <stdio.h>

int main(int argc, char *argv[]) {

    _Bool is_ai_bypass_disabled = true;
    for (int i = 1; i < argc; i++) {

        if (strcmp(argv[i], "--ai") == 0) is_ai_bypass_disabled = false;
        else fprintf(stderr, "unknown argument '%s', ignored.\n", argv[i]);

    }

    platform_enter_base_directory();
    init(is_ai_bypass_disabled);
        
    game_loop();

    game_shutdown();

    return 0;

}
