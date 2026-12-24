#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"

#include "synth.h"

#include <math.h>
#include <stdatomic.h>
#include <string.h>

#define SYNTH_RATE 48000
#define SYNTH_VOICES 48
#define SYNTH_QUEUE 128

typedef enum wave
{
    wave_sine,
    wave_square,
    wave_saw,
    wave_triangle,
    wave_noise,
} wave;

// a sound's layers: each a voice of its own
typedef struct layer
{
    wave wave;
    float f0, f1;       // pitch from, to (Hz; noise: the lowpass's cutoff)
    float duration;     // seconds
    float attack;       // seconds
    float volume;
} layer;

typedef struct recipe
{
    layer layers[3];
    int layers_n;
} recipe;

static const recipe recipes[synth_sound_n] = {
    [synth_shoot] = { { { wave_square, 1300.0f, 420.0f, 0.07f, 0.002f, 0.05f } }, 1 },
    [synth_spawn] = { { { wave_triangle, 260.0f, 620.0f, 0.16f, 0.02f, 0.06f } }, 1 },
    [synth_pop] = { {
        { wave_noise, 6000.0f, 300.0f, 0.28f, 0.001f, 0.22f },
        { wave_sine, 180.0f, 50.0f, 0.22f, 0.001f, 0.22f },
    }, 2 },
    [synth_boom] = { {
        { wave_noise, 4500.0f, 120.0f, 0.7f, 0.002f, 0.35f },
        { wave_sine, 120.0f, 32.0f, 0.6f, 0.002f, 0.4f },
        { wave_saw, 220.0f, 40.0f, 0.3f, 0.002f, 0.06f },
    }, 3 },
    [synth_shard] = { { { wave_sine, 1100.0f, 1650.0f, 0.07f, 0.002f, 0.07f } }, 1 },
    [synth_die] = { {
        { wave_noise, 8000.0f, 80.0f, 1.4f, 0.002f, 0.4f },
        { wave_saw, 520.0f, 30.0f, 1.1f, 0.002f, 0.12f },
        { wave_sine, 90.0f, 25.0f, 1.2f, 0.002f, 0.4f },
    }, 3 },
    [synth_bomb] = { {
        { wave_noise, 3000.0f, 60.0f, 1.8f, 0.01f, 0.45f },
        { wave_sine, 70.0f, 22.0f, 1.5f, 0.005f, 0.6f },
        { wave_triangle, 880.0f, 110.0f, 0.5f, 0.005f, 0.08f },
    }, 3 },
    [synth_ready] = { {
        { wave_triangle, 440.0f, 880.0f, 0.35f, 0.01f, 0.08f },
        { wave_sine, 660.0f, 1320.0f, 0.35f, 0.05f, 0.05f },
    }, 2 },
};

typedef struct voice
{
    int on;
    wave wave;
    float f0, f1, duration, attack, volume;
    float left, right;
    float t;            // seconds played
    float phase;        // cycles
    float low;          // noise's lowpass state
} voice;

typedef struct request
{
    synth_sound sound;
    float pan, pitch;
} request;

static ma_device device;
static int started;
static voice voices[SYNTH_VOICES];
static request queue[SYNTH_QUEUE];
static _Atomic unsigned queue_head, queue_tail;
static _Atomic float master = 0.8f;
static unsigned noise_state = 0x2545f491u;

static float noise(void)
{
    noise_state ^= noise_state << 13;
    noise_state ^= noise_state >> 17;
    noise_state ^= noise_state << 5;
    return (float)(noise_state & 0xffffffu) / (float)0x7fffff - 1.0f;
}

static void begin(const request * const r)
{
    const recipe * const s = &recipes[r->sound];
    for (int l = 0; l < s->layers_n; l++)
    {
        // a free voice, else the oldest
        voice * v = NULL;
        for (int i = 0; i < SYNTH_VOICES && v == NULL; i++) if (!voices[i].on) v = &voices[i];
        if (v == NULL)
        {
            v = &voices[0];
            for (int i = 1; i < SYNTH_VOICES; i++) if (voices[i].t / voices[i].duration > v->t / v->duration) v = &voices[i];
        }
        const layer * const k = &s->layers[l];
        const float pan = r->pan < -1.0f ? -1.0f : r->pan > 1.0f ? 1.0f : r->pan;
        *v = (voice){
            .on = 1, .wave = k->wave,
            .f0 = k->f0 * r->pitch, .f1 = k->f1 * r->pitch,
            .duration = k->duration, .attack = k->attack, .volume = k->volume,
            // (equal power)
            .left = cosf((pan + 1.0f) * 0.25f * 3.14159265f),
            .right = sinf((pan + 1.0f) * 0.25f * 3.14159265f),
        };
    }
}

static void callback(ma_device * const d, void * const output, const void * const input, const ma_uint32 frames)
{
    (void)d, (void)input;
    float * const out = (float *)output;
    memset(out, 0, (size_t)frames * 2u * sizeof(float));
    unsigned head = atomic_load_explicit(&queue_head, memory_order_acquire);
    unsigned tail = atomic_load_explicit(&queue_tail, memory_order_relaxed);
    for (; tail != head; tail++) begin(&queue[tail % SYNTH_QUEUE]);
    atomic_store_explicit(&queue_tail, tail, memory_order_release);

    const float dt = 1.0f / (float)SYNTH_RATE;
    const float gain = atomic_load_explicit(&master, memory_order_relaxed);
    for (int i = 0; i < SYNTH_VOICES; i++)
    {
        voice * const v = &voices[i];
        if (!v->on) continue;
        for (ma_uint32 f = 0; f < frames; f++)
        {
            const float u = v->t / v->duration;
            if (u >= 1.0f)
            {
                v->on = 0;
                break;
            }
            // pitch swept exponentially; the envelope's attack, then (1 - u)^2
            const float pitch = v->f0 * powf(v->f1 / v->f0, u);
            const float env = (v->t < v->attack ? v->t / v->attack : 1.0f) * (1.0f - u) * (1.0f - u);
            float s;
            switch (v->wave)
            {
            case wave_square: s = v->phase < 0.5f ? 0.8f : -0.8f; break;
            case wave_saw: s = 2.0f * v->phase - 1.0f; break;
            case wave_triangle: s = 4.0f * fabsf(v->phase - 0.5f) - 1.0f; break;
            case wave_noise:
            {
                // white noise through a one-pole lowpass at the swept cutoff
                const float a = 1.0f - expf(-2.0f * 3.14159265f * pitch * dt);
                v->low += a * (noise() - v->low);
                s = v->low * 1.6f;
            } break;
            default: s = sinf(2.0f * 3.14159265f * v->phase); break;
            }
            v->phase += pitch * dt;
            v->phase -= floorf(v->phase);
            v->t += dt;
            const float sample = s * env * v->volume * gain;
            out[2u * f] += sample * v->left;
            out[2u * f + 1u] += sample * v->right;
        }
    }
    // (kept under 1: a soft knee)
    for (ma_uint32 f = 0; f < frames * 2u; f++) out[f] = tanhf(out[f]);
}

int synth_start(void)
{
    if (started) return 1;
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = SYNTH_RATE;
    config.dataCallback = callback;
    if (ma_device_init(NULL, &config, &device) != MA_SUCCESS) return 0;
    if (ma_device_start(&device) != MA_SUCCESS)
    {
        ma_device_uninit(&device);
        return 0;
    }
    started = 1;
    return 1;
}

void synth_stop(void)
{
    if (!started) return;
    ma_device_uninit(&device);
    started = 0;
}

void synth_play(const synth_sound sound, const float pan, const float pitch)
{
    if (!started || sound < 0 || sound >= synth_sound_n) return;
    const unsigned head = atomic_load_explicit(&queue_head, memory_order_relaxed);
    const unsigned tail = atomic_load_explicit(&queue_tail, memory_order_acquire);
    // (full: this one's dropped)
    if (head - tail >= SYNTH_QUEUE) return;
    queue[head % SYNTH_QUEUE] = (request){ sound, pan, pitch > 0.0f ? pitch : 1.0f };
    atomic_store_explicit(&queue_head, head + 1u, memory_order_release);
}

void synth_volume(const float volume)
{
    atomic_store_explicit(&master, volume < 0.0f ? 0.0f : volume > 1.0f ? 1.0f : volume, memory_order_relaxed);
}
