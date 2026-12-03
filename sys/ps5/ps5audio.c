/* NetHack may be freely redistributed. See license for details. */

#include "hack.h"

#include <SDL.h>

#if !defined(SDL_AUDIO_DRIVER_PS5)
#error "Build SDL2 with the PS5 audio driver enabled (see sys/ps5/README.md)"
#endif

#define AUDIO_RATE 48000
#define AUDIO_CHANNELS 2
#define AUDIO_FORMAT AUDIO_S16LSB
#define VOICE_COUNT 16

#ifdef PS5_NATIVE
#define SFX_DIR "/app0/sfx/"
#else
#define SFX_DIR "sfx/"
#endif

static struct clip {
    int effect;
    const char *filename;
    Uint8 *data;
    Uint32 length;
} clips[] = {
    { se_door_open, "door-open.wav" },
    { se_door_close, "door-close.wav" },
    { se_melee_hit, "hit.wav" },
    { se_melee_kill, "kill.wav" },
    { se_melee_miss, "miss.wav" },
    { se_pickup_gold, "gold.wav" },
    { se_pickup_item, "pickup.wav" },
    { se_quaff, "quaff.wav" },
    { se_stairs_up, "stairs-up.wav" },
    { se_stairs_down, "stairs-down.wav" },
    { se_splash, "splash.wav" },
};

static struct voice {
    const Uint8 *data;
    Uint32 remaining;
    int volume;
} voices[VOICE_COUNT];

static SDL_AudioDeviceID device;

static void
mix_effects(void *userdata, Uint8 *buffer, int length)
{
    unsigned int i;

    (void) userdata;
    SDL_memset(buffer, 0, length);
    for (i = 0; i < VOICE_COUNT; ++i) {
        struct voice *voice = &voices[i];
        Uint32 count = SDL_min(voice->remaining, (Uint32) length);

        if (count) {
            SDL_MixAudioFormat(buffer, voice->data, AUDIO_FORMAT,
                               count, voice->volume);
            voice->data += count;
            voice->remaining -= count;
        }
    }
}

static void
init_effects(void)
{
    SDL_AudioSpec spec = { 0 };
    unsigned int i;

    if (device)
        return;
    SDL_SetHint(SDL_HINT_AUDIODRIVER, "ps5");
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "nethack: SDL audio init: %s\n", SDL_GetError());
        return;
    }

    spec.freq = AUDIO_RATE;
    spec.format = AUDIO_FORMAT;
    spec.channels = AUDIO_CHANNELS;
    spec.samples = 1024;
    spec.callback = mix_effects;
    device = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
    if (!device) {
        fprintf(stderr, "nethack: open audio: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }

    for (i = 0; i < SIZE(clips); ++i) {
        struct clip *clip = &clips[i];
        SDL_AudioSpec wav;
        char path[128];

        snprintf(path, sizeof path, "%s%s", SFX_DIR, clip->filename);
        if (!SDL_LoadWAV(path, &wav, &clip->data, &clip->length)) {
            fprintf(stderr, "nethack: load %s: %s\n", path, SDL_GetError());
        } else if (wav.freq != AUDIO_RATE || wav.format != AUDIO_FORMAT
                   || wav.channels != AUDIO_CHANNELS) {
            fprintf(stderr, "nethack: incompatible sound format: %s\n", path);
            SDL_FreeWAV(clip->data);
            clip->data = NULL;
        }
    }
    SDL_PauseAudioDevice(device, 0);
    fprintf(stderr, "nethack: sound effects ready (%s)\n",
            SDL_GetCurrentAudioDriver());
}

static void
exit_effects(const char *reason)
{
    unsigned int i;

    (void) reason;
    if (!device)
        return;
    SDL_CloseAudioDevice(device);
    device = 0;
    SDL_memset(voices, 0, sizeof voices);
    for (i = 0; i < SIZE(clips); ++i) {
        SDL_FreeWAV(clips[i].data);
        clips[i].data = NULL;
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

static void
play_effect(char *description, int32_t effect, int32_t volume)
{
    unsigned int clip_index, voice_index;

    (void) description;
    if (!device || volume <= 0)
        return;

    for (clip_index = 0; clip_index < SIZE(clips); ++clip_index)
        if (clips[clip_index].effect == effect && clips[clip_index].data)
            break;
    if (clip_index == SIZE(clips))
        return;

    SDL_LockAudioDevice(device);
    for (voice_index = 0; voice_index < VOICE_COUNT; ++voice_index) {
        struct voice *voice = &voices[voice_index];

        if (!voice->remaining) {
            voice->data = clips[clip_index].data;
            voice->remaining = clips[clip_index].length;
            voice->volume = SDL_min(volume, 100) * SDL_MIX_MAXVOLUME / 100;
            break;
        }
    }
    SDL_UnlockAudioDevice(device);
}

struct sound_procs ps5_sound_procs = {
    SOUNDID(ps5),
    .sound_triggers = SOUND_TRIGGER_SOUNDEFFECTS,
    .sound_init_nhsound = init_effects,
    .sound_exit_nhsound = exit_effects,
    .sound_soundeffect = play_effect,
};
