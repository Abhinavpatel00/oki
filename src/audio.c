/* audio.c -- SndKind -> mu_audio wrapper. Canonical PCM for each SndKind is
 * synthesized once at 48 kHz mono (same formulas as the previous AAudio
 * voice synth) and loaded as mu_audio assets; audio_play() maps the legacy
 * per-kind `param` semantics onto mu_audio gain/pitch:
 *   SND_BOUNCE  param = absolute freq Hz (pentatonic ladder)
 *   SND_STREAK  param = pitch multiplier on 523.25 Hz
 *   SND_WIND    param = 0..1 intensity (freq 300..800 Hz, gain swell)
 *   others      param ignored (canonical buffer, pitch 1)
 */
#include "audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SND_RATE 48000u

typedef struct SndSpec {
    float dur;
    float freq;
    float gain;
} SndSpec;

static const SndSpec kSpecs[SND_COUNT] = {
    [SND_BOUNCE]      = { 0.13f, 260.0f, 0.22f },
    [SND_SPRING]      = { 0.34f, 240.0f, 0.26f },
    [SND_GEM]         = { 0.28f, 880.0f, 0.20f },
    [SND_CRUMBLE]     = { 0.18f, 135.0f, 0.24f },
    [SND_STREAK]      = { 0.48f, 523.25f, 0.24f },
    [SND_DIE]         = { 0.48f, 330.0f, 0.24f },
    [SND_CLICK]       = { 0.035f, 640.0f, 0.14f },
    [SND_WRAP]        = { 0.14f, 320.0f, 0.13f },
    [SND_BONK]        = { 0.065f, 210.0f, 0.16f },
    [SND_NEWBEST]     = { 0.62f, 523.25f, 0.26f },
    [SND_ANGRY]       = { 0.52f, 196.0f, 0.26f },
    [SND_SHIELD]      = { 0.38f, 587.3f, 0.21f },
    [SND_SHIELD_SAVE] = { 0.34f, 330.0f, 0.24f },
    [SND_LIFE_LOST]   = { 0.38f, 440.0f, 0.25f },
    [SND_LIFE_UP]     = { 0.42f, 440.0f, 0.24f },
    [SND_WIND]        = { 0.30f, 300.0f, 0.10f },
};

static float snd_noise(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}

static float clampf_(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Render one canonical voice offline. Mirrors the old AAudio callback math
 * (per-kind envelopes, detuned partials, filtered noise) at param = reference. */
static void render_kind(SndKind kind, float *out, uint32_t frames, uint32_t *rng) {
    const SndSpec *sp = &kSpecs[kind];
    const float freq = sp->freq;
    const float dt = 1.0f / (float)SND_RATE;
    const float tau = 6.28318530718f;
    float phase = 0.0f, phase2 = 0.0f, phase3 = 0.0f;

    for (uint32_t i = 0; i < frames; ++i) {
        float u = (float)i / (float)frames;
        float s = 0.0f;
        switch (kind) {
        case SND_BOUNCE: {
            float env = (1.0f - u) * (1.0f - u);
            float f_inst = freq * (1.0f + 0.45f * expf(-u * 14.0f));
            phase += tau * f_inst * dt;
            s = sinf(phase) * env;
            break;
        }
        case SND_SPRING: {
            float env = sinf(u * 3.14159265f) * (1.0f - 0.5f * u);
            float wob = 1.0f + 0.12f * sinf(u * 42.0f);
            float f_inst = freq * (0.9f + 1.8f * u) * wob;
            phase += tau * f_inst * dt;
            phase2 += tau * (f_inst * 2.0f) * dt;
            s = (0.72f * sinf(phase) + 0.28f * sinf(phase2)) * env;
            break;
        }
        case SND_GEM: {
            float env = expf(-u * 6.5f);
            float f_inst = (u < 0.28f) ? freq : (freq * 1.498f);
            phase += tau * f_inst * dt;
            phase2 += tau * (f_inst * 2.0f) * dt;
            s = (0.75f * sinf(phase) + 0.25f * sinf(phase2)) * env;
            break;
        }
        case SND_CRUMBLE: {
            float env = expf(-u * 9.0f);
            phase += tau * (freq * (1.0f - 0.4f * u)) * dt;
            float thud = sinf(phase) * 0.5f;
            float grit = snd_noise(rng) * 0.5f * expf(-u * 14.0f);
            s = (thud + grit) * env;
            break;
        }
        case SND_STREAK: {
            float env = expf(-u * 4.0f) * (1.0f - expf(-u * 60.0f));
            float mul = (u < 0.18f) ? 1.0f : (u < 0.36f ? 1.25f : (u < 0.56f ? 1.5f : 2.0f));
            float f1 = freq * mul;
            phase += tau * f1 * dt;
            phase2 += tau * (f1 * 1.498f) * dt;
            phase3 += tau * (freq * 2.0f) * dt;
            s = (0.58f * sinf(phase) + 0.26f * sinf(phase2) + 0.16f * sinf(phase3)) * env;
            break;
        }
        case SND_DIE: {
            float env = (1.0f - u) * (1.0f - u);
            float f_inst = freq * expf(-u * 1.35f);
            phase += tau * f_inst * dt;
            phase2 += tau * (f_inst * 0.5f) * dt;
            s = (0.65f * sinf(phase) + 0.35f * sinf(phase2)) * env;
            break;
        }
        case SND_CLICK: {
            float env = expf(-u * 16.0f);
            phase += tau * freq * dt;
            s = sinf(phase) * env;
            break;
        }
        case SND_WRAP: {
            float env = sinf(u * 3.14159265f);
            float f_inst = freq * (1.0f + 0.55f * u);
            phase += tau * f_inst * dt;
            float n = snd_noise(rng);
            phase3 = phase3 * 0.88f + n * 0.12f;
            s = (0.35f * sinf(phase) + 1.8f * phase3) * env;
            break;
        }
        case SND_BONK: {
            float env = expf(-u * 16.0f);
            phase += tau * freq * dt;
            phase2 += tau * (freq * 2.76f) * dt;
            s = (0.72f * sinf(phase) + 0.28f * sinf(phase2)) * env;
            break;
        }
        case SND_NEWBEST: {
            float env = sinf(fminf(u * 6.0f, 1.0f) * 1.5707f) * expf(-u * 3.0f);
            float mul = (u < 0.16f) ? 1.0f : (u < 0.32f ? 1.25f : (u < 0.48f ? 1.5f : 2.0f));
            phase += tau * (freq * mul) * dt;
            phase2 += tau * (freq * mul * 2.0f) * dt;
            s = (0.50f * sinf(phase) + 0.28f * sinf(phase2) + 0.22f * sinf(phase3)) * env;
            phase3 += tau * (freq * 1.25f) * dt;
            break;
        }
        case SND_ANGRY: {
            float env = sinf(fminf(u * 8.0f, 1.0f) * 1.5707f) * expf(-u * 2.6f);
            float f_inst = freq * (1.0f + 1.8f * u);
            phase += tau * f_inst * dt;
            phase2 += tau * (f_inst * 1.498f) * dt;
            float n = snd_noise(rng);
            phase3 = phase3 * 0.82f + n * 0.18f;
            s = (0.52f * sinf(phase) + 0.28f * sinf(phase2) + 0.85f * phase3) * env;
            break;
        }
        case SND_SHIELD: {
            float env = sinf(fminf(u * 6.0f, 1.0f) * 1.5707f) * expf(-u * 4.2f);
            float mul = (u < 0.30f) ? 1.0f : 1.498f;
            phase += tau * (freq * mul) * dt;
            phase2 += tau * (freq * mul * 2.0f) * dt;
            s = (0.72f * sinf(phase) + 0.28f * sinf(phase2)) * env;
            break;
        }
        case SND_SHIELD_SAVE: {
            float env = sinf(u * 3.14159265f);
            float f_inst = freq * (1.0f + 1.25f * u);
            phase += tau * f_inst * dt;
            phase2 += tau * (f_inst * 1.5f) * dt;
            s = (0.68f * sinf(phase) + 0.32f * sinf(phase2)) * env;
            break;
        }
        case SND_LIFE_LOST: {
            float env = sinf(fminf(u * 6.0f, 1.0f) * 1.5707f) * (1.0f - 0.6f * u);
            float f_inst = (u < 0.38f) ? (freq * (1.0f - 0.42f * (u / 0.38f)))
                                       : (freq * (0.65f + 0.65f * ((u - 0.38f) / 0.62f)));
            phase += tau * f_inst * dt;
            phase2 += tau * (f_inst * 1.5f) * dt;
            s = (0.70f * sinf(phase) + 0.30f * sinf(phase2)) * env;
            break;
        }
        case SND_LIFE_UP: {
            float env = sinf(fminf(u * 7.0f, 1.0f) * 1.5707f) * expf(-u * 3.4f);
            float mul = (u < 0.25f) ? 1.0f : (u < 0.50f ? 1.25f : 1.5f);
            phase += tau * (freq * mul) * dt;
            phase2 += tau * (freq * mul * 2.0f) * dt;
            s = (0.76f * sinf(phase) + 0.24f * sinf(phase2)) * env;
            break;
        }
        case SND_WIND: {
            float env = sinf(u * 3.14159265f);
            float n = snd_noise(rng);
            phase3 = phase3 * 0.86f + n * 0.14f;
            phase += tau * freq * (0.4f + 0.6f * u) * dt;
            s = (1.5f * phase3 + 0.30f * sinf(phase)) * env;
            break;
        }
        default:
            s = 0.0f;
            break;
        }
        out[i] = tanhf(s);
    }
}

void audio_init(AudioSys *a) {
    memset(a, 0, sizeof *a);
    atomic_init(&a->muted, false);

    mu_audio_config cfg = { .sample_rate = SND_RATE };
    if (mu_audio_init(&a->ctx, &cfg) != MU_AUDIO_OK) return;
    if (mu_audio_start_device(&a->ctx) != MU_AUDIO_OK) {
        mu_audio_shutdown(&a->ctx);
        return;
    }

    uint32_t rng = 0x9E3779B9u;
    bool ok = true;
    for (uint32_t k = 0; k < (uint32_t)SND_COUNT; ++k) {
        uint32_t frames = (uint32_t)(kSpecs[k].dur * (float)SND_RATE);
        if (frames < 1u) frames = 1u;
        float *pcm = (float *)malloc((size_t)frames * sizeof(float));
        if (!pcm) { ok = false; break; }
        render_kind((SndKind)k, pcm, frames, &rng);
        mu_audio_result r = mu_audio_asset_load_pcm(&a->ctx, pcm, frames, SND_RATE, 1u,
                                                    &a->assets[k]);
        free(pcm);
        if (r != MU_AUDIO_OK) { ok = false; break; }
    }
    a->ready = ok;
    if (!ok) return;

    /* Drop any stale reclaims and make sure assets are audible before first play:
     * mu_audio consumes asset-load commands on the audio thread; a short wait
     * is avoided by also rendering one silent block on this thread is NOT safe
     * while the device runs, so simply start the device before loading (done
     * above) -- the callback will consume loads within a frame or two. */
    (void)mu_audio_collect(&a->ctx);
}

static void apply_master(AudioSys *a) {
    float g = (a->paused || atomic_load_explicit(&a->muted, memory_order_relaxed)) ? 0.0f : 1.0f;
    (void)mu_audio_set_master_gain(&a->ctx, g);
}

void audio_pause(AudioSys *a) {
    if (!a || !a->ready) return;
    a->paused = true;
    apply_master(a);
}

void audio_resume(AudioSys *a) {
    if (!a || !a->ready) return;
    a->paused = false;
    apply_master(a);
}

void audio_quit(AudioSys *a) {
    if (!a || !a->ready) return;
    mu_audio_shutdown(&a->ctx);
    a->ready = false;
}

void audio_play(AudioSys *a, SndKind kind, float param) {
    if (!a || !a->ready || a->paused) return;
    if (atomic_load_explicit(&a->muted, memory_order_relaxed)) return;
    if ((uint32_t)kind >= (uint32_t)SND_COUNT) return;

    float gain = kSpecs[kind].gain;
    float pitch = 1.0f;
    switch (kind) {
    case SND_BOUNCE:
        pitch = clampf_(param > 1.0f ? param : 260.0f, 50.0f, 4000.0f) / 260.0f;
        break;
    case SND_STREAK:
        pitch = clampf_(param > 0.5f ? param : 1.0f, 0.5f, 2.5f);
        break;
    case SND_WIND: {
        float p = clampf_(param, 0.0f, 1.0f);
        pitch = (300.0f + 500.0f * p) / 300.0f;
        gain = 0.10f + 0.14f * p;
        break;
    }
    default:
        break;
    }

    mu_audio_play_desc desc = {
        .asset = a->assets[kind],
        .gain = gain,
        .pan = 0.0f,
        .pitch = clampf_(pitch, 0.05f, 16.0f),
        .bus = 0u,
        .loop = 0u,
        .fade_in_frames = 0u,
    };
    mu_weak_handle voice;
    (void)mu_audio_play(&a->ctx, &desc, &voice);
}
