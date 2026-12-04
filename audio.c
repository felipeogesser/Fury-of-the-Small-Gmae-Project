#include "audio.h"
#include "engine_internal.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <stdbool.h>
#include <stdio.h>

#define AUDIO_DIR "assets/sounds/"
#define AUDIO_PATH_SIZE 256
#define AUDIO_VOLUME_STEPS 10
#define AUDIO_FADE_OUT_MS 800

enum Music {
    MUSIC_NONE,
    MUSIC_AMBIENT,
    MUSIC_MELEE,
    MUSIC_COUNT
};

typedef struct SoundDef {

    const char *file;
    float gain;

} SoundDef;

typedef struct MusicDef {

    const char *file;
    int fade_in_ms;

} MusicDef;

static const SoundDef sound_defs[SOUND_COUNT] = {
    [SOUND_LAUNCH]       = {"lolo_s-mistery-474083.mp3", 1.0f},
    [SOUND_BUTTON]       = {"existentialtaco-confirm-tap-394001.mp3", 0.7f},
    [SOUND_BATTLE_CALL]  = {"dragon-studio-sword-slice-393847.mp3", 1.0f},
    [SOUND_BATTLE_START] = {"freesound_community-f-battle-horn-41746.mp3", 1.0f},
    [SOUND_VICTORY]      = {"freesound_community-medieval-fanfare-6826.mp3", 1.0f},
    [SOUND_DEFEAT]       = {"MNT_HV_brass_fx_war_horn_villain_black_hole_dark_A.wav", 1.0f}
};

static const MusicDef music_defs[MUSIC_COUNT] = {
    [MUSIC_NONE]    = {NULL, 0},
    [MUSIC_AMBIENT] = {"WhatsApp Audio 2026-11-26 at 01.35.09.mp3", 1500},
    [MUSIC_MELEE]   = {"SwordBattle_BW.54354_trimmed.wav", 1200}
};

static Mix_Chunk *sounds[SOUND_COUNT];
static Mix_Music *tracks[MUSIC_COUNT];
static enum Music wanted_music = MUSIC_NONE;
static enum Music current_music = MUSIC_NONE;
static _Bool is_ready = false;
static _Bool is_battle_live = false;
static _Bool is_music_paused = false;
static int sfx_volume = MIX_MAX_VOLUME;

static void asset_path(const char *file, char *path, size_t size) {

    snprintf(path, size, AUDIO_DIR "%s", file);

}

static void load_sounds(void) {

    char path[AUDIO_PATH_SIZE];
    for (int i = 0; i < SOUND_COUNT; i++) {
        asset_path(sound_defs[i].file, path, sizeof(path));
        sounds[i] = Mix_LoadWAV(path);
        if (sounds[i] == NULL) fprintf(stderr, "audio: failed to load %s: %s\n", path, Mix_GetError());
    }

}

static void load_tracks(void) {

    char path[AUDIO_PATH_SIZE];
    for (int i = 0; i < MUSIC_COUNT; i++) {
        if (music_defs[i].file == NULL) continue;
        asset_path(music_defs[i].file, path, sizeof(path));
        tracks[i] = Mix_LoadMUS(path);
        if (tracks[i] == NULL) fprintf(stderr, "audio: failed to load %s: %s\n", path, Mix_GetError());
    }

}

void audio_init(void) {

    if (engine.has_program_been_initialized_with_ai_bypass) return;

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "audio: SDL audio init failed: %s\n", SDL_GetError());
        return;
    }

    Mix_Init(MIX_INIT_OGG | MIX_INIT_MP3);

    if (Mix_OpenAudio(MIX_DEFAULT_FREQUENCY, MIX_DEFAULT_FORMAT, 2, 1024) != 0) {
        fprintf(stderr, "audio: open failed: %s\n", Mix_GetError());
        Mix_Quit();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }

    Mix_AllocateChannels(SOUND_COUNT);
    load_sounds();
    load_tracks();
    is_ready = true;

}

void audio_shutdown(void) {

    if (!is_ready) return;
    is_ready = false;

    Mix_HaltChannel(-1);
    Mix_HaltMusic();
    for (int i = 0; i < SOUND_COUNT; i++) {
        if (sounds[i] != NULL) Mix_FreeChunk(sounds[i]);
        sounds[i] = NULL;
    }
    for (int i = 0; i < MUSIC_COUNT; i++) {
        if (tracks[i] != NULL) Mix_FreeMusic(tracks[i]);
        tracks[i] = NULL;
    }

    Mix_CloseAudio();
    Mix_Quit();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);

}

_Bool audio_is_playing(enum Sound sound) {

    return is_ready && Mix_Playing((int)sound);

}

void audio_play(enum Sound sound) {

    if (!is_ready || sounds[sound] == NULL) return;
    Mix_Volume((int)sound, (int)((float)sfx_volume * sound_defs[sound].gain));
    Mix_PlayChannel((int)sound, sounds[sound], 0);

}

static _Bool is_stinger_playing(void) {

    return audio_is_playing(SOUND_LAUNCH) || audio_is_playing(SOUND_VICTORY) || audio_is_playing(SOUND_DEFEAT);

}

static void resume_music(void) {

    if (is_music_paused) Mix_ResumeMusic();
    is_music_paused = false;

}

void audio_update(void) {

    if (!is_ready) return;

    if (current_music != MUSIC_NONE && !Mix_PlayingMusic()) current_music = MUSIC_NONE;
    if (wanted_music == current_music) return;

    if (current_music != MUSIC_NONE) {
        resume_music();
        if (Mix_FadingMusic() != MIX_FADING_OUT) Mix_FadeOutMusic(AUDIO_FADE_OUT_MS);
        return;
    }

    if (wanted_music == MUSIC_NONE || tracks[wanted_music] == NULL) return;
    if (wanted_music == MUSIC_AMBIENT && is_stinger_playing()) return;

    if (Mix_FadeInMusic(tracks[wanted_music], -1, music_defs[wanted_music].fade_in_ms) == 0) current_music = wanted_music;

}

void audio_scene_entered(enum Scene scene) {

    is_battle_live = scene == BATTLEFIELD;
    wanted_music = is_battle_live ? MUSIC_NONE : MUSIC_AMBIENT;
    audio_update();

}

void audio_battle_engaged(void) {

    if (is_battle_live) wanted_music = MUSIC_MELEE;

}

void audio_battle_paused(_Bool is_paused) {

    if (!is_ready || current_music != MUSIC_MELEE || is_paused == is_music_paused) return;
    if (is_paused) Mix_PauseMusic();
    else Mix_ResumeMusic();
    is_music_paused = is_paused;

}

void audio_battle_ended(_Bool is_victory) {

    is_battle_live = false;
    wanted_music = MUSIC_NONE;
    audio_play(is_victory ? SOUND_VICTORY : SOUND_DEFEAT);

}

static int volume_from_level(int level) {

    if (level < 0) level = 0;
    if (level > AUDIO_VOLUME_STEPS) level = AUDIO_VOLUME_STEPS;
    return level * MIX_MAX_VOLUME / AUDIO_VOLUME_STEPS;

}

void audio_set_music_volume(int level) {

    if (is_ready) Mix_VolumeMusic(volume_from_level(level));

}

void audio_set_sfx_volume(int level) {

    sfx_volume = volume_from_level(level);

}
