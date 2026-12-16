/* Original music and short interface notes, synthesized entirely in memory.
 * Mixer thread owns the playhead, filter history and oscillator phases.
 * Volume and arrangement cross the thread boundary in one atomic word. */
#include "pleb_driver.h"
#include "tune.h"

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>

#define RATE 44100
#define TAU 6.28318530718f
#define STEP (RATE / 8) /* a sixteenth, ~120 beats/minute */

typedef struct {
    unsigned frame, rng;
    float gain, drums, bass, lead, chord[4], lastNoise;
    float echo[STEP*3];
    float frequency[96];
} Song;

static Song song;
static atomic_uint request;

static float wave(float cycles)
{
    return sinf(TAU*cycles);
}

static float tone(float *phase, float increment)
{
    *phase += increment;
    if (*phase > 1) *phase -= 1;
    return wave(*phase) + .23f*wave(2 * *phase) + .09f*wave(3 * *phase);
}

static bool chime(pcmmix_bank *bank, Sound id, int ms, int a, int b, int c)
{
    int samples = RATE * ms / 1000;
    int16_t *pcm = calloc((size_t)samples,sizeof *pcm);
    if (!pcm) return false;
    int notes[] = {a,b,c};
    for (int j=0; j<3; ++j) {
        if (!notes[j]) continue;
        int start = j*samples/5;
        float phase = 0;
        for (int i=start; i<samples; ++i) {
            float t = (float)(i-start)/(samples-start);
            float env = fminf(1,(i-start)/100.f) * (1-t) * (1-t) * (1-t);
            float sound = tone(&phase,song.frequency[notes[j]]);
            pcm[i] += (int16_t)(sound*env*6100);
        }
    }
    if (pcmmix_bank_take(bank,id,0,pcm,(size_t)samples,1,1)) return true;
    free(pcm);
    return false;
}

bool tune_init(pcmmix_bank *bank)
{
    song = (Song){.rng=765u};
    atomic_store(&request,0);
    for (int i=0; i<ARRAY_COUNT(song.frequency); ++i)
        song.frequency[i] = (440.f / RATE) * exp2f((i-69)/12.f);
    return chime(bank,SFX_MOVE,68,76,0,0) &&
           chime(bank,SFX_ACCEPT,215,69,76,81) &&
           chime(bank,SFX_BACK,185,72,67,0) &&
           chime(bank,SFX_GO,455,57,64,76) &&
           chime(bank,SFX_GATE,510,69,76,84) &&
           chime(bank,SFX_PASS,119,81,88,0) &&
           chime(bank,SFX_FINISH,940,69,76,85) &&
           chime(bank,SFX_WARNING,206,69,69,0);
}

void tune_volume(unsigned volume, bool race)
{
    atomic_store_explicit(&request,volume | (race ? 16u : 0),memory_order_relaxed);
}

static float percussion(int step, int sample, float noise)
{
    /* Exponentially swept kick, high-passed hats and a gated backbeat. */
    float t = ((step%4)*STEP+sample) / (float)RATE;
    float kick = wave(51*t + 1.76f*(1-expf(-48*t))) * expf(-13*t);
    float hats = (noise-song.lastNoise) * (step%2 ? .052f : .107f) * expf(-sample/612.f);
    song.lastNoise = noise;
    float snare = ((step/4)&1) ? (noise*.5f+.24f*wave(173*t))*expf(-19*t) : 0;
    return kick*.55f + hats + snare;
}

void tune_generate(float *dst, size_t frames, void *user)
{
    (void)user;
    /* A minor, borrowed major seventh, then a two-bar turnaround. */
    static const int harmony[][5] = {
        {33,52,57,60,67}, {29,53,57,60,64}, {36,52,55,60,67}, {31,50,55,59,64},
        {33,52,57,60,64}, {29,53,57,60,67}, {26,50,57,60,65}, {28,52,56,59,62}
    };
    static const int melody[][16] = {
        {1,0,3,0,4,0,0,2,0,0,3,0,1,0,0,0},
        {0,0,1,0,2,0,0,0,3,0,1,0,4,0,3,0},
        {1,0,0,2,0,0,3,0,4,0,0,0,2,0,1,0},
        {3,0,4,0,3,0,2,0,1,0,0,0,0,0,0,0}
    };
    unsigned controls = atomic_load_explicit(&request,memory_order_relaxed);
    /* Bring the lighter menu arrangement forward without raising the
     * race mix over the engine and the warning chimes. */
    float target = (controls&15u)*((controls&16u) ? .031f : .045f);
    if (!target && song.gain < .0001f) return;
    for (size_t i = 0; i < frames; ++i) {
        int sample = (int)(song.frame % STEP);
        int step = (int)(song.frame / STEP);
        int bar = step/16, sub = step%16;
        const int *chord = harmony[bar%8];
        song.gain += (target-song.gain)*.0015f;
        song.drums += (((controls&16u) ? 1.f : .28f)-song.drums)*.0003f;
        float beat = (sample+(sub%2)*STEP) / (2.f*STEP);
        float sidechain = .64f + .36f*clampf(beat*5,0,1);
        int bassNote = chord[0] + ((sub/2==3 || sub/2==6) ? 12 : 0);
        float bass = tone(&song.bass,song.frequency[bassNote]) *
                     fminf(1,beat*78) * (1-beat*beat) * .36f;
        float pad = 0;
        for (int n = 0; n < 4; ++n)
            pad += tone(&song.chord[n],song.frequency[chord[n+1]]*(1+n*.00093f));
        float fade = fminf(1,(16-sub-(float)sample/STEP)*1.7f);
        pad *= .057f*fade*fminf(1,(sub+(float)sample/STEP)*1.5f);
        int note = melody[(bar+bar/8)%4][sub];
        float lead = 0;
        if (note && (bar < 16 || bar >= 20)) {
            float t = (float)sample/STEP;
            float env = fminf(1,t*21)*(1-t)*(1-t);
            lead = tone(&song.lead,song.frequency[chord[note]+12])*env*.22f;
        }
        float *echo = &song.echo[song.frame % ARRAY_COUNT(song.echo)];
        lead += *echo * .38f;
        *echo = lead;
        song.rng = song.rng*1664525u+1013904223u;
        float noise = (song.rng>>8)/8388608.f - 1;
        float drums = percussion(sub,sample,noise);
        dst[i] = song.gain*((bass+pad)*sidechain+lead+drums*song.drums);
        if (++song.frame == 32*16*STEP) song.frame = 0;
    }
}
