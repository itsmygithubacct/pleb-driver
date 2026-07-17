/*
 * Pleb Driver - native C kitty-protocol driving game.
 *
 * The game keeps the same broad shape as the existing C terminal games:
 * global state, fixed 60 Hz logic, software RGBA framebuffer, and a
 * threaded zlib/base64 Kitty presenter in term.c.
 */
#ifndef PLEB_DRIVER_H
#define PLEB_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "kitty_keyboard.h"

#define TICK_DT (1.0f / 60.0f)
#define TICK_MS 16.666666f

#define MAX_TRAFFIC 32
#define MAX_PARTICLES 180
#define MAX_SPEED_LINES 90

enum {
    KEY_ENTER = 1000, KEY_BACKSPACE, KEY_TAB, KEY_ESC,
    KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT
};

enum {
    GS_TITLE,
    GS_PLAYING,
    GS_CRASHED,
    GS_GAMEOVER
};

enum {
    TRAFFIC_CAR,
    TRAFFIC_TRUCK,
    TRAFFIC_BARRIER
};

typedef struct {
    bool active;
    float z;
    float x;
    float w;
    float h;
    int type;
    uint32_t color;
    bool passed;
} Traffic;

typedef struct {
    bool active;
    float x, y, vx, vy;
    float life, maxLife, size;
    uint32_t color;
} Particle;

typedef struct {
    bool active;
    float x, y;
    float length;
    float life;
} SpeedLine;

typedef struct {
    float x;
    float speed;
    float distance;
    float boost;
    float health;
    float steer;
    float sideSpeed;
    float yaw;
    float pitch;
    float roll;
    float y;
    float vy;
    float airTime;
    bool airborne;
    bool boosting;
    bool crashed;
} CarState;

typedef struct {
    int state;
    int W, H;
    bool quit, headless;

    CarState car;
    Traffic traffic[MAX_TRAFFIC];
    Particle particles[MAX_PARTICLES];
    SpeedLine speedLines[MAX_SPEED_LINES];

    int frameCount;
    int score;
    int bestScore;
    int bonusScore;
    int combo;
    float crashTimer;
    float cameraShake;
    float screenFlash;
    float lastSpawnZ;
    float lastRampZ;
    float roadSeed;

    float holdAccel;
    float holdBrake;
    float holdLeft;
    float holdRight;
    float holdBoost;
    bool heldControls;
    bool heldAccel;
    bool heldBrake;
    bool heldLeft;
    bool heldRight;
    bool heldBoost;

    uint32_t rng;
} GameState;

extern GameState G;

float frandf(void);
void frand_seed(uint32_t seed);
float clampf(float v, float lo, float hi);

void game_init(int w, int h, uint32_t seed);
void game_shutdown(void);
void game_reset_to_title(void);
void game_start_run(void);
void game_tick(void);
void game_handle_key(int key);
void game_set_held_controls(bool available, bool accel, bool brake,
                            bool left, bool right, bool boost);
void game_autopilot_tick(void);

typedef enum {
    PD_SOUND_ENGINE_IDLE = 0,
    PD_SOUND_ENGINE_POWER,
    PD_SOUND_TIRE_ROLL,
    PD_SOUND_NITRO_LOOP,
    PD_SOUND_BOOST,
    PD_SOUND_JUMP_TAKEOFF,
    PD_SOUND_JUMP_LANDING,
    PD_SOUND_TRAFFIC_IMPACT,
    PD_SOUND_CRASH,
    PD_SOUND_COUNT
} pd_sound_id;

bool pd_sound_init(const char *argv0);
void pd_sound_shutdown(void);
void pd_sound_emergency_stop(void);
void pd_sound_update(void);
void pd_sound_play(pd_sound_id id, float volume, float pitch);
void pd_sound_set_muted(bool muted);
bool pd_sound_validate_assets(const char *argv0);

float road_center(float z);
float road_half_width(float z);
float road_curve(float z);
float ramp_height(float z);
bool road_has_ramp(float z);
float game_safe_speed(void);

void render_init(int w, int h);
void render_shutdown(void);
void render_frame(void);
uint8_t *render_fb(void);

bool term_init(int *outW, int *outH);
void term_present(const uint8_t *rgba, int w, int h);
int term_read_input(void);
bool term_next_key_event(kittykb_event *event);
bool term_key_down(uint32_t key);
bool term_has_release_events(void);
void term_shutdown(void);
void term_emergency_restore(void);

#endif
