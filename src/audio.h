#pragma once
/* audio.h -- SndKind wrapper over mu_lib mu_audio (miniaudio backend).
 *
 * Implementation lives in src/audio.c; the single MU_AUDIO_IMPLEMENTATION
 * TU is src/audio_impl.c. PCM assets are synthesized at runtime from the
 * same formulas the old AAudio voice synth used, then handed to mu_audio
 * via mu_audio_asset_load_pcm.
 */
#include "mu/mu_audio.h"

#include <stdatomic.h>
#include <stdbool.h>

typedef enum SndKind {
    SND_BOUNCE = 0,
    SND_SPRING,
    SND_GEM,
    SND_CRUMBLE,
    SND_STREAK,
    SND_DIE,
    SND_CLICK,
    SND_WRAP,
    SND_BONK,
    SND_NEWBEST,
    SND_ANGRY,
    SND_SHIELD,
    SND_SHIELD_SAVE,
    SND_LIFE_LOST,
    SND_LIFE_UP,
    SND_WIND,
    SND_COUNT
} SndKind;

typedef struct AudioSys {
    mu_audio_context ctx;
    mu_weak_handle   assets[SND_COUNT];
    atomic_bool      muted;
    bool             ready;
    bool             paused;
} AudioSys;

void audio_init(AudioSys *a);
void audio_pause(AudioSys *a);
void audio_resume(AudioSys *a);
void audio_quit(AudioSys *a);
void audio_play(AudioSys *a, SndKind kind, float param);
