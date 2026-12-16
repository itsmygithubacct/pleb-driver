#include "pleb_driver.h"
#include "kitty_terminal_session.h"

#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static kittyts_session terminal;
static unsigned down;
static volatile sig_atomic_t active;
static kittyfb_stats totals;
static const char *transport;
static bool key_events;
static int retry_tick;
static unsigned slowdowns;
static kittyfb_stats last_sample;
static bool sampling;

bool term_init(int *w, int *h)
{
    kittyts_options options;
    kittyts_options_init(&options);
    options.focus_events = true;
    options.bracketed_paste = true;
    options.framebuffer.install_winch_handler = false;
    options.framebuffer.min_width = 160;
    options.framebuffer.min_height = 96;
    kittyts_session_init(&terminal);
    if (kittyts_start(&terminal, STDIN_FILENO, STDOUT_FILENO, &options) != 0)
        return false;
    active = true;
    transport = kittyts_active_transport(&terminal) == KITTYFB_TRANSPORT_SHM ? "shm" : "inline";
    *w = kittyts_width(&terminal);
    *h = kittyts_height(&terminal);
    return true;
}

bool term_resize(int *w, int *h)
{
    if (!kittyts_check_resize(&terminal, w, h)) return false;
    sampling = false;
    retry_tick = 0;
    return true;
}

bool term_present(const uint8_t *rgba, int w, int h)
{
    return kittyts_present(&terminal, rgba, w, h);
}

/* Keep the controls at 60 Hz even when the transport is saturated.
 * At the higher limit, a third or more lost frames over a full sample
 * costs more than a steady 30 fps. Probe again after six seconds. */
bool term_fast_frames(void)
{
    if (!running() || !opt(OPT_FPS)) {
        sampling = false;
        retry_tick = 0;
        return false;
    }
    if (G.ticks < retry_tick) return false;
    kittyfb_stats now;
    kittyts_get_stats(&terminal, &now);
    uint64_t frames = now.frames_presented - last_sample.frames_presented;
    if (!sampling || frames >= 30) {
        bool slow = sampling && (now.frames_dropped-last_sample.frames_dropped)*3 >= frames;
        last_sample = now;
        sampling = !slow;
        if (slow) {
            ++slowdowns;
            retry_tick = G.ticks + 6*TICK_HZ;
            return false;
        }
    }
    return true;
}

/* Track individual sources: releasing Up must not cancel a held W. A
 * short press and release in the same input batch still gets one tick. */
static unsigned control(int key)
{
    const int keys[] = {'w',KEY_UP,'s',KEY_DOWN,'a',KEY_LEFT,'d',KEY_RIGHT,' '};
    for (int i = 0; i < ARRAY_COUNT(keys); ++i)
        if (keys[i] == key) return 1u << i;
    return 0;
}

static void on_key(kittykb_event event)
{
    bool release = event.action == KITTYKB_ACTION_RELEASE;
    if (release) event.modifiers = 0;
    int key = game_key_from_event(&event);
    if (key < 0) return;
    unsigned bit = control(key);
    if (release) {
        down &= ~bit;
        return;
    }
    if (event.action != KITTYKB_ACTION_PRESS) return;
    if (running() && bit && key_events) {
        down |= bit;
        if (bit & 3) G.gasTicks = 1;
        if (bit & 12) G.brakeTicks = 1;
        if (bit & 48) G.leftTicks = 1;
        if (bit & 192) G.rightTicks = 1;
        if (bit & 256) G.boostTicks = 1;
        return;
    }
    game_key(key);
    if (!running()) down = 0;
}

bool term_update(bool *changed)
{
    struct pollfd pfd = {STDIN_FILENO, POLLIN, 0};
    if (poll(&pfd, 1, 0) > 0 && (pfd.revents & (POLLHUP|POLLERR|POLLNVAL))) return false;
    if (kittyts_read_input(&terminal) < 0 || kittyts_failed(&terminal)) return false;
    /* A busy terminal can answer the capability query after the initial
     * probe timeout. Honor that answer before dispatching the batch. */
    key_events = kittyts_has_release_events(&terminal);
    kittyin_event event;
    while (kittyts_next_event(&terminal, &event)) {
        *changed = true;
        if (event.kind == KITTYIN_EVENT_FOCUS) {
            game_focus(event.data.focus.focused);
            down = 0;
        } else if (event.kind == KITTYIN_EVENT_KEY) on_key(event.data.key);
    }
    if (!running()) down = 0;
    G.held = (Controls){down&3, down&12, down&48, down&192, down&256};
    return true;
}

void term_emergency_restore(void)
{
    if (active) kittyts_emergency_restore(&terminal);
}

static void finish_packets(void)
{
    /* Wait briefly for the last asynchronous graphics packet before the
     * input layer pops the keyboard stack. On a stall keep the SDK's full
     * interrupted-packet recovery sequence. */
    for (int i = 0; i < 60; ++i) {
        kittyfb_stats stats;
        kittyts_get_stats(&terminal, &stats);
        if (stats.encode_failures) return;
        if (stats.frames_presented == stats.frames_encoded + stats.frames_dropped) {
#if KITTYFB_VERSION_MAJOR == 0 && KITTYFB_VERSION_MINOR == 4 && KITTYFB_VERSION_PATCH == 0
            /* The pinned 0.4.0 reuses its emergency prefix and redundant
             * sync resets on ordinary exits. Kilix reports a stray ST.
             * Match that exact legacy sequence only, on a drained stream,
             * preserving image deletes, cursor and alt-screen controls.
             * Remove this shim with the next framebuffer pin. */
            static const char prefix[] = "\033[?2026l\033\\";
            static const char reset[] = "\033[?2026l";
            kittyfb_session *fb = &terminal.framebuffer;
            char *s = fb->emergency;
            if (strncmp(s, prefix, sizeof prefix-1) == 0) {
                char *clean = s + sizeof prefix-1;
                char *end = strstr(clean, reset);
                if (end) {
                    memmove(end, end + sizeof reset-1, strlen(end + sizeof reset-1)+1);
                    fb->emergency_length = strlen(clean);
                    memmove(s, clean, fb->emergency_length+1);
                }
            }
#endif
            return;
        }
        nanosleep(&(struct timespec){.tv_nsec=1000000}, NULL);
    }
}

void term_shutdown(void)
{
    if (!active) return;
    finish_packets();
    kittyts_get_stats(&terminal, &totals);
    kittyts_stop(&terminal);
    active = false;
}

void term_report(double seconds)
{
    fprintf(stderr, "Driver %s, %s, %.2f s: %llu submitted, %llu encoded (%.1f/s), "
            "%llu dropped, %llu failed.\n",transport,
            key_events ? "key events" : "press only", seconds,
            (unsigned long long)totals.frames_presented,
            (unsigned long long)totals.frames_encoded,
            seconds > 0 ? totals.frames_encoded / seconds : 0,
            (unsigned long long)totals.frames_dropped,
            (unsigned long long)totals.encode_failures);
    if (slowdowns) fprintf(stderr,"Temporary switches to 30 fps: %u.\n",slowdowns);
}
