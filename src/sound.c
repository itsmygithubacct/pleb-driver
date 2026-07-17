/* Optional banked audio: four continuously controlled layers plus one-shots. */
#include "pleb_driver.h"
#include "pcm_mixer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    int16_t *data;
    size_t frames;
} PdSample;

static const char *const sample_names[PD_SOUND_COUNT] = {
    [PD_SOUND_ENGINE_IDLE] = "engine_idle.wav",
    [PD_SOUND_ENGINE_POWER] = "engine_power.wav",
    [PD_SOUND_TIRE_ROLL] = "tire_roll.wav",
    [PD_SOUND_NITRO_LOOP] = "nitro_loop.wav",
    [PD_SOUND_BOOST] = "boost.wav",
    [PD_SOUND_JUMP_TAKEOFF] = "jump_takeoff.wav",
    [PD_SOUND_JUMP_LANDING] = "jump_landing.wav",
    [PD_SOUND_TRAFFIC_IMPACT] = "traffic_impact.wav",
    [PD_SOUND_CRASH] = "crash.wav",
};

static PdSample samples[PD_SOUND_COUNT];
static pcmmix mixer;
static bool mixer_started;
static bool muted;
static bool edge_state_ready;
static bool previous_boost;
static bool previous_airborne;
static int previous_game_state;
static int loop_handles[4] = {-1, -1, -1, -1};
static char asset_root[768] = "assets";

static bool is_directory(const char *path)
{
    return path && *path && access(path, R_OK) == 0;
}

static void sound_paths_init(const char *argv0)
{
    const char *override = getenv("PLEB_DRIVER_ASSETS");
    char directory[640];
    char candidate[768];
    char *slash;

    if (override && *override) {
        (void)snprintf(asset_root, sizeof asset_root, "%s", override);
        return;
    }
    if (is_directory("assets/sfx")) return;
    if (!argv0 || !strchr(argv0, '/')) return;
    (void)snprintf(directory, sizeof directory, "%s", argv0);
    slash = strrchr(directory, '/');
    if (!slash) return;
    if (slash == directory) slash[1] = '\0';
    else *slash = '\0';
    (void)snprintf(candidate, sizeof candidate, "%s/assets", directory);
    if (is_directory(candidate)) {
        (void)snprintf(asset_root, sizeof asset_root, "%s", candidate);
        return;
    }
    (void)snprintf(candidate, sizeof candidate,
                   "%s/../share/pleb-driver/assets", directory);
    if (is_directory(candidate))
        (void)snprintf(asset_root, sizeof asset_root, "%s", candidate);
}

static bool load_one(pd_sound_id id, bool report)
{
    char path[1024];
    char error[256];
    (void)snprintf(path, sizeof path, "%s/sfx/%s", asset_root,
                   sample_names[id]);
    samples[id].data = pcmmix_wav_load(path, &samples[id].frames,
                                       error, sizeof error);
    if (samples[id].data) return true;
    if (report)
        (void)fprintf(stderr, "invalid or missing sound: %s (%s)\n", path,
                      error);
    return false;
}

bool pd_sound_init(const char *argv0)
{
    pcmmix_options options;
    bool loaded = true;

    if (mixer_started) return true;
    sound_paths_init(argv0);
    for (int id = 0; id < PD_SOUND_COUNT; ++id)
        if (!load_one((pd_sound_id)id, false)) loaded = false;
    pcmmix_options_init(&options);
    options.max_voices = 20;
    if (pcmmix_start(&mixer, &options)) {
        mixer_started = true;
        pcmmix_set_enabled(&mixer, !muted);
    }
    edge_state_ready = false;
    return loaded;
}

void pd_sound_shutdown(void)
{
    if (mixer_started) pcmmix_stop(&mixer);
    mixer_started = false;
    for (int i = 0; i < 4; ++i) loop_handles[i] = -1;
    for (int id = 0; id < PD_SOUND_COUNT; ++id) {
        pcmmix_wav_free(samples[id].data);
        samples[id] = (PdSample){0};
    }
    edge_state_ready = false;
}

void pd_sound_emergency_stop(void)
{
    /* Fatal-signal exit closes the inherited sink pipe immediately. */
}

void pd_sound_play(pd_sound_id id, float volume, float pitch)
{
    pcmmix_sample clip;
    if (!mixer_started || id < 0 || id >= PD_SOUND_COUNT ||
        !samples[id].data)
        return;
    clip = (pcmmix_sample){samples[id].data, samples[id].frames};
    (void)pcmmix_play(&mixer, &clip, volume, pitch);
}

static void set_loop(int slot, pd_sound_id id, float volume, float pitch)
{
    pcmmix_sample clip;
    if (!mixer_started || !samples[id].data) return;
    if (loop_handles[slot] > 0 &&
        pcmmix_voice_set(&mixer, loop_handles[slot], volume, pitch))
        return;
    clip = (pcmmix_sample){samples[id].data, samples[id].frames};
    loop_handles[slot] = pcmmix_loop(&mixer, &clip, volume, pitch);
}

void pd_sound_update(void)
{
    const bool driving = G.state == GS_PLAYING;
    const float speed = clampf(G.car.speed / 215.0f, 0.0f, 1.15f);
    const bool throttle = G.heldControls ? G.heldAccel : G.holdAccel > 0.0f;
    const float active = driving ? 1.0f : 0.0f;

    set_loop(0, PD_SOUND_ENGINE_IDLE,
             active * (0.15f - fminf(speed, 1.0f) * 0.08f),
             0.86f + speed * 0.20f);
    set_loop(1, PD_SOUND_ENGINE_POWER,
             active * (0.035f + speed * 0.20f + (throttle ? 0.055f : 0.0f)),
             0.72f + speed * 0.45f);
    set_loop(2, PD_SOUND_TIRE_ROLL,
             active * (!G.car.airborne ? speed * 0.24f : 0.0f),
             0.72f + speed * 0.50f);
    set_loop(3, PD_SOUND_NITRO_LOOP,
             active * (G.car.boosting ? 0.26f : 0.0f), 0.92f + speed * 0.16f);

    if (!edge_state_ready) {
        previous_boost = G.car.boosting;
        previous_airborne = G.car.airborne;
        previous_game_state = G.state;
        edge_state_ready = true;
        return;
    }
    if (driving && G.car.boosting && !previous_boost)
        pd_sound_play(PD_SOUND_BOOST, 0.52f, 0.96f + speed * 0.12f);
    if (driving && G.car.airborne && !previous_airborne)
        pd_sound_play(PD_SOUND_JUMP_TAKEOFF, 0.55f, 0.95f + speed * 0.10f);
    if (driving && !G.car.airborne && previous_airborne)
        pd_sound_play(PD_SOUND_JUMP_LANDING, 0.72f, 0.92f + speed * 0.08f);
    if (G.state == GS_CRASHED && previous_game_state == GS_PLAYING)
        pd_sound_play(PD_SOUND_CRASH, 0.92f, 1.0f);

    previous_boost = G.car.boosting;
    previous_airborne = G.car.airborne;
    previous_game_state = G.state;
}

void pd_sound_set_muted(bool value)
{
    muted = value;
    if (mixer_started) pcmmix_set_enabled(&mixer, !muted);
}

bool pd_sound_validate_assets(const char *argv0)
{
    bool valid = true;
    sound_paths_init(argv0);
    for (int id = 0; id < PD_SOUND_COUNT; ++id) {
        PdSample sample = {0};
        PdSample saved = samples[id];
        samples[id] = sample;
        if (!load_one((pd_sound_id)id, true)) valid = false;
        pcmmix_wav_free(samples[id].data);
        samples[id] = saved;
    }
    return valid;
}
