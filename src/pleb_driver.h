/* Pleb Driver - fixed-step simulation, menus and presentation. */
#ifndef PLEB_DRIVER_H
#define PLEB_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "kitty_keyboard.h"

#define TICK_HZ 60
#define TICK_DT (1.0f / TICK_HZ)
#define MAX_TRAFFIC 24
#define DISTRICTS 4
#define LEG_METERS 1500
#define TOUR_METERS (LEG_METERS * DISTRICTS)
#define TOUR_SEED 0x504c4542u
#define PAINTS 7
#define MAX_RECORD 99999999
#define MIN_WIDTH 500
#define MIN_HEIGHT 310
#define ARRAY_COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

typedef enum { TOUR, ENDLESS, MODES } Mode;
typedef enum { CRUISE, SPORT, PRO, LEVELS } Level;
typedef enum { IDLE, DRIVING, FINISHING, RESULTS } Phase;
typedef enum { NONE, COMPLETED, WRECKED, TIMED_OUT } Outcome;
typedef enum { COUPE, VAN, TRUCK } Vehicle;
typedef enum { NOTICE_NONE, PASS, CLOSE_PASS, LANDING, HIT, GATE } Notice;
typedef enum {
    DRIVE, HOME, PAUSE, SETTINGS, GUIDE, GARAGE, CONFIRM, SUMMARY
} Page;
typedef enum { RESTART, ABANDON, QUIT } ConfirmAction;
enum {
    KEY_ENTER = 1000, KEY_BACKSPACE, KEY_TAB, KEY_ESC,
    KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT
};
typedef enum {
    OPT_THROTTLE, OPT_STEER, OPT_VIEW, OPT_UNITS, OPT_HINTS,
    OPT_HUD, OPT_CONTRAST, OPT_MOTION, OPT_FPS,
    OPT_MUTE, OPT_ENGINE, OPT_EFFECTS, OPT_MUSIC,
    OPTIONS
} Option;

typedef struct {
    const char *label;
    int limit, initial;
    const char *hint;
} Setting;

typedef struct {
    int score, meters, time; /* time in ticks, zero until a tour finish */
} Record;

typedef struct {
    int option[OPTIONS];
    Level level;
    int paint;
    Record records[MODES][LEVELS];
    int bestChain, bestAir, finishes;
} Profile;

typedef struct {
    Page page;
    int row, tab;
    Page parent;
    int parentRow;
    ConfirmAction action;
} Menu;

typedef struct {
    bool active, passed, hit;
    Vehicle type;
    int lane, group, hitTicks;
    uint32_t color;
    float z, speed, cruise; /* relative metres, metres per second */
} Traffic;

typedef struct {
    float x, speed, steer, sideSpeed;
    float yaw, roll, pitch, lift, vy;
    float boost, health, boostDelay, grace, airTime;
    bool boosting, airborne, braking, throttle, shoulder;
} Car;

typedef struct {
    bool accel, brake, left, right, boost;
} Controls;

typedef struct {
    int W, H;
    bool quit, readOnly, dirty, focused;
    Profile profile;
    Menu menu;
    Phase phase;
    Mode mode;
    Outcome outcome;
    uint32_t sessionSeed, seed, rng;
    int uiTicks, muteTicks;

    /* The run is a self-contained timeline. Only DRIVE advances it. */
    Car car;
    Traffic traffic[MAX_TRAFFIC];
    Controls held;
    int gasTicks, brakeTicks, leftTicks, rightTicks, boostTicks;
    double distance;
    int ticks, leg, remaining, endTicks;
    int score, bonus, chain, chainTicks, bestChain, passes, nearPasses, jumps;
    int nextGroup;
    float waveGap;
    Notice notice;
    int noticeTicks, reward;
    float shake, sparkSide;
    int sparks;
    bool newRecord, newTime;
    unsigned unlocked;
} GameState;

extern GameState G;
extern const Setting settings[OPTIONS];
extern const char *const level_names[LEVELS];
extern const char *const mode_names[MODES];
extern const char *const paint_names[PAINTS];
extern const char *const paint_goals[PAINTS];
extern const uint32_t paint_colors[PAINTS];

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int opt(Option option) { return G.profile.option[option]; }
static inline bool running(void) { return G.phase == DRIVING && G.menu.page == DRIVE; }
static inline bool game_fits(void) { return G.W >= MIN_WIDTH && G.H >= MIN_HEIGHT; }
static inline bool showroom_active(void)
{
    return game_fits() && G.focused && G.phase == IDLE && !opt(OPT_MOTION) &&
           (G.menu.page == HOME || (G.menu.page == GARAGE && !G.menu.tab));
}

void game_init(int w, int h, uint32_t seed);
void game_home(void);
void game_start(Mode mode, uint32_t seed);
void game_tick(void);
void game_clear_controls(void);
void game_key(int key);
void game_focus(bool focused);
void game_resize(int w, int h);
int game_key_from_event(const kittykb_event *event);
void game_autopilot(void);
float vehicle_half_width(Vehicle type);
float vehicle_half_length(Vehicle type);
float traffic_x(const Traffic *t);
float corner_pull(double z, float speed);
int gate_seconds(void);
int medal(int ticks);
int medal_target(int rank);
bool paint_open(int index);
void profile_defaults(Profile *p);
void profile_open(void);
void profile_flush(void);
void profile_close(void);
int menu_count(void);
const char *menu_label(int row);
int menu_setting(int row);
void setting_value(Option id, char *text, size_t capacity);
void format_time(int ticks, char *text, size_t capacity);

typedef enum {
    PD_SOUND_ENGINE_IDLE, PD_SOUND_ENGINE_POWER, PD_SOUND_TIRE_ROLL,
    PD_SOUND_NITRO_LOOP, PD_SOUND_BOOST, PD_SOUND_JUMP_TAKEOFF,
    PD_SOUND_JUMP_LANDING, PD_SOUND_TRAFFIC_IMPACT, PD_SOUND_CRASH,
    PD_SOUND_COUNT,
    SFX_MOVE = PD_SOUND_COUNT, SFX_ACCEPT, SFX_BACK, SFX_GO, SFX_GATE,
    SFX_PASS, SFX_FINISH, SFX_WARNING, SFX_COUNT
} Sound;

bool pd_sound_init(bool offline);
void pd_sound_shutdown(void);
void pd_sound_update(void);
void pd_sound_play(Sound id, float volume, float pitch);
bool pd_sound_check(void);
bool pd_sound_unavailable(void);

bool render_init(int w, int h);
void render_shutdown(void);
void render_frame(void);
uint8_t *render_fb(void);

bool term_init(int *w, int *h);
bool term_present(const uint8_t *rgba, int w, int h);
bool term_fast_frames(void);
bool term_update(bool *changed);
void term_report(double seconds);
bool term_resize(int *w, int *h);
void term_shutdown(void);
void term_emergency_restore(void);

#endif
