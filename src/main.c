#include "pleb_driver.h"
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void on_signal(int sig)
{
    (void)sig;
    pd_sound_emergency_stop();
    term_emergency_restore();
    _exit(1);
}

static bool event_matches_letter(const kittykb_event *event, char lower)
{
    char upper = (char)(lower - 'a' + 'A');
    return kittykb_event_matches_key(event, (uint32_t)(unsigned char)lower) ||
           kittykb_event_matches_key(event, (uint32_t)(unsigned char)upper);
}

static int game_key_from_event(const kittykb_event *event)
{
    static const char letters[] = "acdqsw";
    for (size_t i = 0; i < sizeof letters - 1; i++)
        if (event_matches_letter(event, letters[i])) return letters[i];

    switch (event->key) {
    case KITTYKB_KEY_ENTER: return KEY_ENTER;
    case KITTYKB_KEY_BACKSPACE: return KEY_BACKSPACE;
    case KITTYKB_KEY_TAB: return KEY_TAB;
    case KITTYKB_KEY_ESCAPE: return KEY_ESC;
    case KITTYKB_KEY_UP: return KEY_UP;
    case KITTYKB_KEY_DOWN: return KEY_DOWN;
    case KITTYKB_KEY_RIGHT: return KEY_RIGHT;
    case KITTYKB_KEY_LEFT: return KEY_LEFT;
    default:
        return event->key <= (uint32_t)INT_MAX ? (int)event->key : -1;
    }
}

static bool driving_control_key(int key)
{
    return key == KEY_UP || key == KEY_DOWN || key == KEY_LEFT ||
           key == KEY_RIGHT || key == 'w' || key == 's' || key == 'a' ||
           key == 'd' || key == ' ';
}

static bool interrupt_event(const kittykb_event *event)
{
    return event->key == 3u ||
           (event_matches_letter(event, 'c') &&
            (event->modifiers & KITTYKB_MOD_CTRL) != 0u);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void sleep_ms(double ms)
{
    if (ms <= 0.0) return;
    struct timespec ts = {
        (time_t)(ms / 1000.0),
        (long)(fmod(ms, 1000.0) * 1000000.0)
    };
    nanosleep(&ts, NULL);
}

static void dump_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", G.W, G.H);
    const uint8_t *p = render_fb();
    for (int i = 0; i < G.W * G.H; i++)
        fwrite(p + i * 4, 1, 3, f);
    fclose(f);
    printf("wrote %s\n", path);
}

static int selftest(unsigned seed, int ticks)
{
    if (ticks <= 0) ticks = 3600;
    game_init(1000, 640, seed);

    int crashes = 0;
    for (int i = 0; i < ticks; i++) {
        game_autopilot_tick();
        game_tick();
        if (!isfinite(G.car.x) || !isfinite(G.car.speed) ||
            !isfinite(G.car.distance) || !isfinite(G.car.boost)) {
            printf("FAIL: non-finite state at tick %d\n", i);
            game_shutdown();
            return 1;
        }
        if (G.state == GS_GAMEOVER) {
            crashes++;
            game_start_run();
        }
        if (G.car.health < -100.0f || G.car.boost < -1.0f || G.car.boost > 101.0f) {
            printf("FAIL: invalid meters at tick %d health=%.2f boost=%.2f\n",
                   i, G.car.health, G.car.boost);
            game_shutdown();
            return 1;
        }
    }

    printf("PASS: seed=%u ticks=%d distance=%d score=%d crashes=%d\n",
           seed, ticks, (int)G.car.distance, G.score, crashes);
    game_shutdown();
    return 0;
}

static int input_test(void)
{
    int failures = 0;
#define EXPECT(condition, label) do { \
    if (!(condition)) { fprintf(stderr, "FAIL: %s\n", label); failures++; } \
    else printf("PASS: %s\n", label); \
} while (0)
    game_init(1000, 640, 1337);
    game_start_run();

    game_set_held_controls(true, true, false, true, false, true);
    game_tick();
    EXPECT(G.car.steer < 0.0f && G.car.boosting,
           "acceleration, steering, and boost apply simultaneously");

    G.car.steer = 0.0f;
    G.car.sideSpeed = 0.0f;
    game_set_held_controls(true, true, false, true, true, false);
    game_tick();
    EXPECT(fabsf(G.car.steer) < 0.001f && !G.car.boosting,
           "opposite steering holds cancel without releasing acceleration");

    G.car.steer = 0.0f;
    game_set_held_controls(true, true, false, false, true, false);
    game_tick();
    EXPECT(G.car.steer > 0.0f && G.heldAccel && !G.heldBoost,
           "releasing one control preserves the other held controls");

    game_set_held_controls(false, false, false, false, false, false);
    G.car.steer = 0.0f;
    game_handle_key('w');
    game_handle_key('a');
    game_handle_key(' ');
    game_tick();
    EXPECT(G.car.steer < 0.0f && G.car.boosting,
           "legacy press-only fallback retains simultaneous latches");
    for (int i = 0; i < 8; i++) game_tick();
    EXPECT(G.holdAccel <= 0.0f && G.holdLeft <= 0.0f &&
           G.holdBoost <= 0.0f && !G.car.boosting,
           "legacy input latches expire without release events");

    game_shutdown();
#undef EXPECT
    return failures ? 1 : 0;
}

static int render_test(unsigned seed)
{
    game_init(1000, 640, seed);
    render_init(G.W, G.H);

    render_frame();
    dump_ppm("render_title.ppm");

    game_start_run();
    for (int i = 0; i < 260; i++) {
        game_autopilot_tick();
        game_tick();
    }
    render_frame();
    dump_ppm("render_driving.ppm");

    G.state = GS_CRASHED;
    G.car.health = 0.0f;
    G.cameraShake = 12.0f;
    G.screenFlash = 0.4f;
    render_frame();
    dump_ppm("render_crashed.ppm");

    G.state = GS_GAMEOVER;
    G.screenFlash = 0.0f;
    render_frame();
    dump_ppm("render_gameover.ppm");

    render_shutdown();
    game_shutdown();
    return 0;
}

static int run_interactive(const char *argv0)
{
    int w, h;
    if (!term_init(&w, &h)) {
        fprintf(stderr, "pleb-driver: needs an interactive kitty-protocol terminal\n");
        fprintf(stderr, "or run --selftest / --render-test.\n");
        return 1;
    }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    atexit(pd_sound_shutdown);
    atexit(term_shutdown);

    game_init(w, h, (uint32_t)time(NULL));
    render_init(w, h);
    (void)pd_sound_init(argv0);
    bool muted = false;

    const double frameMs = 1000.0 / 30.0;
    double next = now_ms();

    while (!G.quit) {
        kittykb_event event;
        if (term_read_input() < 0) {
            G.quit = true;
            break;
        }
        bool heldInput = term_has_release_events();
        while (term_next_key_event(&event)) {
            if (event.action != KITTYKB_ACTION_PRESS) continue;
            if (interrupt_event(&event)) {
                G.quit = true;
                continue;
            }
            int key = game_key_from_event(&event);
            if (key == 'm') {
                muted = !muted;
                pd_sound_set_muted(muted);
                continue;
            }
            if (key < 0 || (heldInput && G.state == GS_PLAYING &&
                            driving_control_key(key))) continue;
            game_handle_key(key);
        }
        if (G.quit) break;
        game_set_held_controls(
            heldInput,
            term_key_down('w') || term_key_down(KITTYKB_KEY_UP),
            term_key_down('s') || term_key_down(KITTYKB_KEY_DOWN),
            term_key_down('a') || term_key_down(KITTYKB_KEY_LEFT),
            term_key_down('d') || term_key_down(KITTYKB_KEY_RIGHT),
            term_key_down(' '));

        game_tick();
        game_tick();

        render_frame();
        term_present(render_fb(), G.W, G.H);

        next += frameMs;
        double wait = next - now_ms();
        if (wait < -100.0) next = now_ms();
        sleep_ms(wait);
    }

    pd_sound_shutdown();
    render_shutdown();
    game_shutdown();
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--selftest")) {
        unsigned seed = argc > 2 ? (unsigned)strtoul(argv[2], NULL, 10) : 1337u;
        int ticks = argc > 3 ? atoi(argv[3]) : 3600;
        return selftest(seed, ticks);
    }
    if (argc > 1 && !strcmp(argv[1], "--input-test")) {
        return input_test();
    }
    if (argc > 1 && !strcmp(argv[1], "--render-test")) {
        unsigned seed = argc > 2 ? (unsigned)strtoul(argv[2], NULL, 10) : 1337u;
        return render_test(seed);
    }
    if (argc > 1 && !strcmp(argv[1], "--sound-test")) {
        return pd_sound_validate_assets(argv[0]) ? 0 : 1;
    }
    if (argc > 1 && !strcmp(argv[1], "--version")) {
        printf("pleb-driver 0.1.0\n");
        return 0;
    }
    return run_interactive(argv[0]);
}
