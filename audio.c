#include "audio.h"
#include "engine_internal.h"
#include "rng.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <stdbool.h>
#include <stdio.h>

#define AUDIO_DIR "assets/sounds/"
#define AUDIO_PATH_SIZE 256
#define AUDIO_MAX_VARIANTS 8
#define AUDIO_CHANNELS 32
#define AUDIO_VOLUME_STEPS 10
#define AUDIO_MUSIC_FADE_IN_MS 1500
#define AUDIO_MUSIC_FADE_OUT_MS 800

enum SfxKind {
    SFX_HORN,
    SFX_CLASH,
    SFX_SCREAM,
    SFX_KIND_COUNT
};

typedef struct SfxDef {

    const char *name;
    int voices;
    Uint32 min_interval_ms;
    float min_gain;
    float max_gain;

} SfxDef;

typedef struct SfxBank {

    Mix_Chunk *variants[AUDIO_MAX_VARIANTS];
    int variant_count;
    Uint32 last_played_ms;

} SfxBank;

static const SfxDef sfx_defs[SFX_KIND_COUNT] = {
    [SFX_HORN]   = {"horn",   2,  0,   1.0f,  1.0f},
    [SFX_CLASH]  = {"clash",  14, 45,  0.35f, 0.8f},
    [SFX_SCREAM] = {"scream", 10, 70,  0.5f,  1.0f}
};

static const char *extensions[] = {".ogg", ".wav", ".mp3", ".flac"};

static SfxBank banks[SFX_KIND_COUNT];
static Mix_Music *drums = NULL;
static _Bool is_ready = false;
static int sfx_volume = MIX_MAX_VOLUME;

static _Bool find_file(const char *stem, char *path, size_t size) {

    for (size_t i = 0; i < sizeof(extensions) / sizeof(extensions[0]); i++) {
        snprintf(path, size, AUDIO_DIR "%s%s", stem, extensions[i]);
        SDL_RWops *file = SDL_RWFromFile(path, "rb");
        if (file == NULL) continue;
        SDL_RWclose(file);
        return true;
    }
    return false;

}

static Mix_Chunk *load_chunk(const char *stem) {

    char path[AUDIO_PATH_SIZE];
    if (!find_file(stem, path, sizeof(path))) return NULL;
    Mix_Chunk *chunk = Mix_LoadWAV(path);
    if (chunk == NULL) fprintf(stderr, "audio: failed to load %s: %s\n", path, Mix_GetError());
    return chunk;

}

static void load_bank(enum SfxKind kind) {

    SfxBank *bank = &banks[kind];
    const char *name = sfx_defs[kind].name;
    char stem[AUDIO_PATH_SIZE];

    Mix_Chunk *single = load_chunk(name);
    if (single != NULL) bank->variants[bank->variant_count++] = single;

    for (int i = 1; i <= AUDIO_MAX_VARIANTS && bank->variant_count < AUDIO_MAX_VARIANTS; i++) {
        snprintf(stem, sizeof(stem), "%s_%d", name, i);
        Mix_Chunk *chunk = load_chunk(stem);
        if (chunk != NULL) bank->variants[bank->variant_count++] = chunk;
    }

    if (bank->variant_count == 0) fprintf(stderr, "audio: no sounds found for '%s' in " AUDIO_DIR "\n", name);

}

static void assign_channel_groups(void) {

    int next = 0;
    for (int kind = 0; kind < SFX_KIND_COUNT; kind++) {
        Mix_GroupChannels(next, next + sfx_defs[kind].voices - 1, kind);
        next += sfx_defs[kind].voices;
    }

}

static void load_music(void) {

    char path[AUDIO_PATH_SIZE];
    if (!find_file("drums", path, sizeof(path))) {
        fprintf(stderr, "audio: no drums music found in " AUDIO_DIR "\n");
        return;
    }
    drums = Mix_LoadMUS(path);
    if (drums == NULL) fprintf(stderr, "audio: failed to load %s: %s\n", path, Mix_GetError());

}

void audio_init(void) {

    if (engine.has_program_been_initialized_with_ai_bypass) return;

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "audio: SDL audio init failed: %s\n", SDL_GetError());
        return;
    }

    Mix_Init(MIX_INIT_OGG | MIX_INIT_MP3 | MIX_INIT_FLAC);

    if (Mix_OpenAudio(MIX_DEFAULT_FREQUENCY, MIX_DEFAULT_FORMAT, 2, 1024) != 0) {
        fprintf(stderr, "audio: open failed: %s\n", Mix_GetError());
        Mix_Quit();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }

    Mix_AllocateChannels(AUDIO_CHANNELS);
    assign_channel_groups();
    for (int kind = 0; kind < SFX_KIND_COUNT; kind++) load_bank((enum SfxKind)kind);
    load_music();
    is_ready = true;

}

void audio_shutdown(void) {

    if (!is_ready) return;
    is_ready = false;

    Mix_HaltChannel(-1);
    Mix_HaltMusic();
    for (int kind = 0; kind < SFX_KIND_COUNT; kind++) {
        for (int i = 0; i < banks[kind].variant_count; i++) Mix_FreeChunk(banks[kind].variants[i]);
        banks[kind].variant_count = 0;
    }
    if (drums != NULL) Mix_FreeMusic(drums);
    drums = NULL;

    Mix_CloseAudio();
    Mix_Quit();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);

}

static int free_channel(enum SfxKind kind) {

    const int channel = Mix_GroupAvailable((int)kind);
    if (channel != -1) return channel;
    if (kind == SFX_HORN) return Mix_GroupOldest((int)kind);
    return -1;

}

static void play(enum SfxKind kind) {

    if (!is_ready || sfx_volume == 0) return;

    SfxBank *bank = &banks[kind];
    if (bank->variant_count == 0) return;

    const SfxDef *def = &sfx_defs[kind];
    const Uint32 now = SDL_GetTicks();
    if (bank->last_played_ms != 0 && now - bank->last_played_ms < def->min_interval_ms) return;

    const int channel = free_channel(kind);
    if (channel == -1) return;

    Mix_Chunk *chunk = bank->variants[rng_below(RNG_COSMETIC, (uint32_t)bank->variant_count)];
    const float gain = def->min_gain + (def->max_gain - def->min_gain) * rng_unit(RNG_COSMETIC);
    Mix_Volume(channel, (int)((float)sfx_volume * gain));
    if (Mix_PlayChannel(channel, chunk, 0) != -1) bank->last_played_ms = now;

}

static void start_drums(void) {

    if (drums == NULL || Mix_PlayingMusic()) return;
    Mix_FadeInMusic(drums, -1, AUDIO_MUSIC_FADE_IN_MS);

}

static void stop_drums(void) {

    if (Mix_PlayingMusic()) Mix_FadeOutMusic(AUDIO_MUSIC_FADE_OUT_MS);

}

void audio_scene_entered(enum Scene scene) {

    if (!is_ready) return;

    if (scene == BATTLEFIELD) {
        stop_drums();
        play(SFX_HORN);
        return;
    }

    if (Mix_FadingMusic() == MIX_FADING_OUT) Mix_HaltMusic();
    start_drums();

}

void audio_melee_swing(void) {

    play(SFX_CLASH);

}

void audio_unit_killed(void) {

    play(SFX_SCREAM);

}

static int volume_from_level(int level) {

    if (level < 0) level = 0;
    if (level > AUDIO_VOLUME_STEPS) level = AUDIO_VOLUME_STEPS;
    return level * MIX_MAX_VOLUME / AUDIO_VOLUME_STEPS;

}

void audio_set_music_volume(int level) {

    if (!is_ready) return;
    Mix_VolumeMusic(volume_from_level(level));

}

void audio_set_sfx_volume(int level) {

    sfx_volume = volume_from_level(level);

}
