#include "pleb_driver.h"
#include "checks.h"
#include "road.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define REQUIRE(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL: %s at line %d\n", #test, __LINE__); return 1; \
} } while (0)

int input_test(void)
{
    game_init(1000,640,1337);
    kittykb_event ctrl = {.key='c',.modifiers=KITTYKB_MOD_CTRL};
    REQUIRE(game_key_from_event(&ctrl) < 0);
    REQUIRE(game_key_from_event(&(kittykb_event){.key=3}) < 0);
    game_key(KEY_ENTER);
    REQUIRE(running());
    G.held = (Controls){.accel=true,.left=true,.boost=true};
    game_tick();
    REQUIRE(G.car.steer < 0 && G.car.throttle && G.car.boosting);
    G.held.right = true;
    G.car.steer = 0;
    game_tick();
    REQUIRE(!G.car.steer && G.car.boosting);
    G.held.left = G.held.boost = false;
    game_tick();
    REQUIRE(G.car.steer > 0 && G.car.throttle && !G.car.boosting);
    game_clear_controls();
    G.car.steer = 0;
    game_key('w'); game_key('a'); game_key(' ');
    game_tick();
    REQUIRE(G.car.steer < 0 && G.car.boosting && G.car.throttle);
    for (int i=0; i<9; ++i) game_tick();
    REQUIRE(!G.gasTicks && !G.boostTicks && !G.leftTicks && !G.car.boosting);
    game_key(KEY_ESC);
    REQUIRE(G.menu.page == PAUSE);
    GameState atPause = G;
    for (int i=0; i<600; ++i) game_tick();
    REQUIRE(!memcmp(&atPause,&G,sizeof G));
    game_key(KEY_UP); game_key(KEY_ENTER);
    REQUIRE(G.menu.page == CONFIRM && !G.quit);
    game_key(KEY_ENTER);
    REQUIRE(G.menu.page == PAUSE && !G.quit);
    game_key(KEY_ESC);
    REQUIRE(running());
    game_focus(false); game_key(KEY_ESC);
    REQUIRE(G.menu.page == PAUSE);
    game_focus(true); game_key(KEY_ESC);
    REQUIRE(running());
    game_key('q');
    REQUIRE(!G.quit && G.menu.page == CONFIRM);
    game_key(KEY_RIGHT); game_key(KEY_ENTER);
    REQUIRE(G.quit);
    puts("PASS: chords, legacy latches, interrupts, pause, focus and deliberate exit");
    return 0;
}

int selftest(unsigned seed, unsigned ticks)
{
    game_init(1000,640,seed);
    game_start(ENDLESS,seed);
    unsigned crashes = 0;
    for (unsigned i=0; i<ticks; ++i) {
        double last = G.distance;
        game_autopilot();
        game_tick();
        const Car *c = &G.car;
        REQUIRE(isfinite(c->x) && fabsf(c->x)<9);
        REQUIRE(isfinite(c->speed) && c->speed>=0 && c->speed<77);
        REQUIRE(isfinite(G.distance) && G.distance>=last);
        REQUIRE(c->health>=0 && c->health<=100 && c->boost>=0 && c->boost<=100);
        REQUIRE(isfinite(c->lift) && c->lift>=0 && c->lift<5);
        if (G.phase == FINISHING) {
            ++crashes;
            game_start(ENDLESS,road_hash(seed+crashes));
        }
    }
    printf("PASS: seed=%u ticks=%u distance=%.0f score=%d crashes=%u passes=%d jumps=%d\n",
           seed,ticks,G.distance,G.score,crashes,G.passes,G.jumps);
    return 0;
}

static bool snapshot(const char *name)
{
    char file[80];
    snprintf(file,sizeof file,"render_%s.ppm",name);
    render_frame();
    const uint8_t *rgba = render_fb();
    if (!rgba) return false;
    FILE *out = fopen(file,"wb");
    if (!out) return false;
    fprintf(out,"P6\n%d %d\n255\n",G.W,G.H);
    uint8_t *row = malloc((size_t)G.W*3);
    bool ok = row != NULL;
    for (int y=0; y<G.H && ok; ++y) {
        for (int x=0; x<G.W; ++x) memcpy(row+3*x,rgba+4*(y*G.W+x),3);
        ok = fwrite(row,3,(size_t)G.W,out) == (size_t)G.W;
    }
    free(row);
    if (fclose(out)) ok = false;
    if (ok) printf("wrote %s\n",file);
    return ok;
}

static int capture_run(unsigned seed)
{
    if (!game_fits()) {
        REQUIRE(snapshot("resize"));
        game_key('q');
        REQUIRE(snapshot("quit"));
        return 0;
    }
    REQUIRE(snapshot("title"));
    game_key('s'); game_key('s'); game_key(KEY_ENTER);
    REQUIRE(snapshot("garage"));
    game_key(KEY_ESC); game_key('s'); game_key(KEY_ENTER);
    REQUIRE(snapshot("guide"));
    game_key(KEY_ESC); game_key('s'); game_key(KEY_ENTER);
    REQUIRE(snapshot("settings"));
    game_key(KEY_TAB); game_key(KEY_DOWN);
    REQUIRE(snapshot("display"));
    game_key(KEY_TAB); game_key(KEY_DOWN);
    REQUIRE(snapshot("audio"));
    game_key(KEY_ESC);
    game_home();
    game_key(KEY_ENTER);
    REQUIRE(snapshot("start"));
    bool jump = false, boost = false;
    for (int i=0; i<10000 && running(); ++i) {
        static const char *const gates[DISTRICTS] = {
            "gate_canyon", "gate_ridge", "gate_port", "finish_line"
        };
        int leg = G.leg;
        double before = G.distance, approach = (leg+1)*LEG_METERS-21;
        game_autopilot();
        game_tick();
        if (before<approach && G.distance>=approach) REQUIRE(snapshot(gates[leg]));
        if (i == 286) REQUIRE(snapshot("driving"));
        if (G.car.lift>2.1f && !jump) { REQUIRE(snapshot("jump")); jump=true; }
        if (G.distance>1300 && G.car.boosting && !boost) {
            REQUIRE(snapshot("boost"));
            boost=true;
        }
        if (i==1200) {
            game_key(KEY_ESC); REQUIRE(snapshot("pause"));
            game_key('q'); REQUIRE(snapshot("quit"));
            game_key(KEY_ESC); game_key(KEY_ESC);
        }
        if (i==1810) REQUIRE(snapshot("canyon"));
        if (i==3300) REQUIRE(snapshot("ridge"));
        if (i==4606) REQUIRE(snapshot("bridge"));
        if (i==5200) REQUIRE(snapshot("port"));
    }
    REQUIRE(G.outcome==COMPLETED && jump && boost);
    for (int i=0; i<60; ++i) game_tick();
    REQUIRE(snapshot("finish"));
    game_key(KEY_ESC); game_key('s'); game_key('s'); game_key(KEY_ENTER);
    game_key(KEY_TAB);
    REQUIRE(G.menu.page==GARAGE && G.menu.tab && snapshot("records"));
    game_key(KEY_ESC); game_key(KEY_ESC);
    REQUIRE(G.menu.page==HOME && G.menu.row==2);
    game_start(ENDLESS,seed);
    G.held = (Controls){.accel=true,.right=true};
    for (int i=0; i<9000 && running(); ++i) game_tick();
    REQUIRE(G.outcome==WRECKED);
    REQUIRE(snapshot("crashed"));
    for (int i=0; i<60; ++i) game_tick();
    REQUIRE(snapshot("gameover"));
    return 0;
}

int render_test(unsigned seed, unsigned w, unsigned h)
{
    game_init((int)w,(int)h,seed);
    REQUIRE(render_init((int)w,(int)h));
    int result = capture_run(seed);
    render_shutdown();
    return result;
}

static double seconds(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC,&time);
    return time.tv_sec+time.tv_nsec*1e-9;
}

static int compare_time(const void *a, const void *b)
{
    double va = *(const double *)a, vb = *(const double *)b;
    return (va>vb)-(va<vb);
}

static int measure(unsigned frames, double *ms)
{
    REQUIRE(ms!=NULL);
    double sum=0;
    game_start(TOUR,TOUR_SEED);
    for (unsigned i=0; i<frames; ++i) {
        int until = (int)(i*5600./frames);
        while (G.ticks<until && running()) {
            game_autopilot();
            game_tick();
        }
        double start = seconds();
        render_frame();
        REQUIRE(render_fb());
        ms[i] = (seconds()-start)*1000;
        sum += ms[i];
    }
    qsort(ms,frames,sizeof *ms,compare_time);
    printf("Render + RGBA %dx%d, %u frames: mean %.2f ms, median %.2f ms, "
           "95th %.2f ms, max %.2f ms\n",G.W,G.H,frames,sum/frames,ms[frames/2],
           ms[frames*95/100],ms[frames-1]);
    return 0;
}

int benchmark(unsigned w, unsigned h, unsigned frames)
{
    game_init((int)w,(int)h,TOUR_SEED);
    REQUIRE(render_init((int)w,(int)h));
    double *ms = malloc(frames*sizeof *ms);
    int result = measure(frames,ms);
    free(ms);
    render_shutdown();
    return result;
}
