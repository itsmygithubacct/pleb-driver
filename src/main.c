#include "pleb_driver.h"
#include "checks.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;

static void stop(int signal_number)
{
    stopping = signal_number;
}

static void fatal(int signal_number)
{
    term_emergency_restore();
    _exit(128 + signal_number);
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static int play(unsigned seed, bool save, bool stats)
{
    signal(SIGINT, SIG_IGN);
    signal(SIGTERM, stop);
    signal(SIGHUP, stop);
    int w,h;
    if (!term_init(&w,&h)) {
        fprintf(stderr,"pleb-driver needs a Kilix or kitty graphics terminal.\n");
        return 1;
    }
    signal(SIGABRT, fatal);
    signal(SIGSEGV, fatal);
    signal(SIGFPE, fatal);
    signal(SIGBUS, fatal);

    game_init(w,h,seed);
    if (save) profile_open();
    else G.readOnly = true;
    (void)pd_sound_init(false);
    bool ok = render_init(w,h);
    const double tick = 1. / TICK_HZ;
    double start = now(), next = start, frame = next;
    bool changed = true;
    int refreshes = 0;
    while (ok && !stopping && !G.quit) {
        double t = now();
        /* Never simulate a backlog from a suspended or blocked terminal. */
        if (t-next > .125) next = t;
        if (t < next) {
            nanosleep(&(struct timespec){.tv_nsec=(long)((next-t)*1e9)},NULL);
            continue;
        }
        if (!term_update(&changed)) { ok = false; break; }
        if (G.quit) break;
        if (term_resize(&w,&h)) {
            if (!render_init(w,h)) { ok = false; break; }
            changed = true;
        }
        bool was_muting = G.muteTicks > 0;
        Phase prev = G.phase;
        do {
            game_tick();
            next += tick;
        } while (t >= next);
        profile_flush();
        if ((was_muting && !G.muteTicks) || G.phase != prev) changed = true;
        bool animate = running() || showroom_active() || G.phase == FINISHING;
        if (changed && !running()) frame = t;
        if (animate && frame > t + 2*tick) frame = t;
        if (t >= frame-.0005) {
            if (changed || animate || !refreshes) render_frame();
            ok = term_present(render_fb(),w,h);
            double period = term_fast_frames() ? tick : tick * 2;
            /* A full transport queue can drop the first static frame on
             * pause or resize. Repeat the canvas twice before idling. */
            if (animate) refreshes = 0;
            else {
                if (changed) refreshes = 2;
                else if (refreshes) --refreshes;
                period = refreshes ? tick * 7 : 1;
            }
            changed = false;
            frame += period;
            if (frame < t) frame = t+period;
        }
    }
    profile_close();
    term_shutdown();
    if (stats) term_report(now()-start);
    pd_sound_shutdown();
    render_shutdown();
    if (!ok) fprintf(stderr,"pleb-driver: terminal or framebuffer unavailable.\n");
    return stopping ? 128+stopping : !ok;
}

static bool number(const char *arg, unsigned limit, unsigned *out)
{
    char *end;
    errno = 0;
    unsigned long n = strtoul(arg,&end,10);
    if (errno || *arg == '-' || end == arg || *end || n > limit) return false;
    *out = (unsigned)n;
    return true;
}

static int usage(int code)
{
    fputs("Usage: pleb-driver [--no-save] [--seed N] [--stats]\n"
          "       pleb-driver --input-test | --sound-test | --version\n"
          "       pleb-driver --selftest [seed [ticks]]\n"
          "       pleb-driver --render-test [seed [width height]]\n"
          "       pleb-driver --benchmark [width height [frames]]\n"
          "Esc pauses. Choose Quit and confirm to exit.\n",code?stderr:stdout);
    return code;
}

int main(int argc, char **argv)
{
    unsigned seed = 1337, ticks = 3600, w = 1000, h = 640, frames = 240;
    if (argc == 2) {
        if (!strcmp(argv[1],"--version")) { puts("pleb-driver 0.2.0-dev"); return 0; }
        if (!strcmp(argv[1],"--help")) return usage(0);
        if (!strcmp(argv[1],"--sound-test")) return pd_sound_check() ? 0 : 1;
        if (!strcmp(argv[1],"--input-test")) return input_test();
    }
    if (argc >= 2 && !strcmp(argv[1],"--selftest")) {
        if (argc > 4 || (argc > 2 && !number(argv[2],UINT32_MAX,&seed)) ||
            (argc > 3 && !number(argv[3],100000000,&ticks)) || !ticks) return usage(2);
        return selftest(seed,ticks);
    }
    if (argc >= 2 && !strcmp(argv[1],"--render-test")) {
        if (argc > 5 || argc == 4 || (argc > 2 && !number(argv[2],UINT32_MAX,&seed)) ||
            (argc == 5 && (!number(argv[3],4096,&w) || !number(argv[4],2160,&h))) ||
            w<160 || h<96) return usage(2);
        return render_test(seed,w,h);
    }
    if (argc >= 2 && !strcmp(argv[1],"--benchmark")) {
        if (argc == 3 || argc > 5 || (argc >= 4 && (!number(argv[2],4096,&w) ||
            !number(argv[3],2160,&h))) || (argc==5 && !number(argv[4],100000,&frames)) ||
            !frames || w<160 || h<96) return usage(2);
        return benchmark(w,h,frames);
    }
    seed = (unsigned)time(NULL);
    bool save = true, stats = false;
    for (int i=1; i<argc; ++i) {
        if (!strcmp(argv[i],"--no-save")) save = false;
        else if (!strcmp(argv[i],"--stats")) stats = true;
        else if (!strcmp(argv[i],"--seed") && i+1<argc) {
            if (!number(argv[++i],UINT32_MAX,&seed)) return usage(2);
        } else return usage(2);
    }
    return play(seed,save,stats);
}
