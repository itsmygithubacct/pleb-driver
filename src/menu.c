#include "pleb_driver.h"
#include "road.h"

#include <stdio.h>

const Setting settings[OPTIONS] = {
    [OPT_THROTTLE] = {"Auto throttle", 1, 0, "Stay on the gas until you brake."},
    [OPT_STEER] = {"Steering", 2, 1, "Set the response to steering taps."},
    [OPT_VIEW] = {"Camera", 1, 0, "High view shows more of the road."},
    [OPT_UNITS] = {"Speed units", 1, 0, "Choose the speedometer units."},
    [OPT_HINTS] = {"Road guide", 1, 1, "Show bend and jump directions."},
    [OPT_HUD] = {"Instruments", 1, 0, "Enlarge speed and gauge readouts."},
    [OPT_CONTRAST] = {"High contrast", 1, 0, "Bright lane lines and solid panels."},
    [OPT_MOTION] = {"Reduce motion", 1, 0, "Stop shake, streaks and menu motion."},
    [OPT_FPS] = {"Frame limit", 1, 0, "Physics always runs at 60 Hz."},
    [OPT_MUTE] = {"Mute all", 1, 0, "Press M anywhere to toggle sound."},
    [OPT_ENGINE] = {"Engine", 10, 8, "Set idle and acceleration volume."},
    [OPT_EFFECTS] = {"Effects", 10, 8, "Road, boost and menu volume."},
    [OPT_MUSIC] = {"Music", 10, 4, "Set the synth soundtrack volume."}
};

static int cycle(int n, int count)
{
    return count > 1 ? (n + count) % count : 0;
}

void format_time(int ticks, char *text, size_t capacity)
{
    int sec = ticks / TICK_HZ;
    snprintf(text, capacity, "%d:%02d.%02d", sec / 60, sec % 60,
             ticks % TICK_HZ * 100 / TICK_HZ);
}

void setting_value(Option id, char *text, size_t capacity)
{
    static const char *const steering[] = {"Soft", "Standard", "Quick"};
    const char *value;
    int n = opt(id);
    switch (id) {
    case OPT_STEER: value = steering[n]; break;
    case OPT_VIEW: value = n ? "High" : "Chase"; break;
    case OPT_UNITS: value = n ? "MPH" : "KM/H"; break;
    case OPT_HUD: value = n ? "Large" : "Normal"; break;
    case OPT_FPS: value = n ? "60 FPS" : "30 FPS"; break;
    case OPT_ENGINE: case OPT_EFFECTS: case OPT_MUSIC:
        snprintf(text, capacity, "%d%%", n * 10);
        return;
    default: value = n ? "On" : "Off"; break;
    }
    snprintf(text, capacity, "%s", value);
}

static const int page_start[] = {0, OPT_HUD, OPT_MUTE, OPTIONS};
static const char *const home[] = {
    "Coast Tour", "Endless", "Garage", "How to play", "Settings", "Quit"
};
static const char *const paused[] = {
    "Resume", "Restart", "How to play", "Settings", "Main menu", "Quit"
};
static const char *const results[] = {"Retry", "Main menu", "Quit"};

int menu_count(void)
{
    switch (G.menu.page) {
    case HOME: return ARRAY_COUNT(home);
    case PAUSE: return ARRAY_COUNT(paused);
    case GUIDE: return 1;
    case SETTINGS: return 2 + page_start[G.menu.tab + 1] - page_start[G.menu.tab];
    case GARAGE: return G.menu.tab ? 1 : PAINTS + 2;
    case CONFIRM: return 2;
    case SUMMARY: return ARRAY_COUNT(results);
    default: return 0;
    }
}

int menu_setting(int row)
{
    if (G.menu.page != SETTINGS || row <= 0 || row >= menu_count() - 1) return -1;
    return page_start[G.menu.tab] + row - 1;
}

const char *menu_label(int row)
{
    static const char *const tabs[] = {"Driving", "Display", "Audio"};
    if (row < 0 || row >= menu_count()) return "";
    switch (G.menu.page) {
    case HOME: return home[row];
    case PAUSE: return paused[row];
    case SUMMARY: return results[row];
    case GARAGE:
        if (G.menu.tab) return "Back to paints";
        if (row == PAINTS) return "Records";
        return row < PAINTS ? paint_names[row] : "Back";
    case SETTINGS:
        if (row == 0) return tabs[G.menu.tab];
        if (row < menu_count() - 1) return settings[menu_setting(row)].label;
        return "Back";
    case CONFIRM:
        if (!row) return "Cancel";
        if (G.menu.action == RESTART) return "Restart";
        if (G.menu.action == ABANDON) return "Main menu";
        return "Quit game";
    default: return "Back";
    }
}

static void open_page(Page page)
{
    G.menu = (Menu){.page = page, .parent = G.menu.page, .parentRow = G.menu.row,
                    .row = page == GARAGE ? G.profile.paint : 0};
    game_clear_controls();
}

static void pause(void)
{
    G.menu = (Menu){.page = PAUSE};
    game_clear_controls();
}

static void garage_tab(void)
{
    G.menu.tab ^= 1;
    G.menu.row = G.menu.tab ? 0 : G.profile.paint;
}

static void back(void)
{
    if (G.menu.page == GARAGE && G.menu.tab) {
        garage_tab();
    } else if (G.menu.page == PAUSE) {
        if (!G.focused) return;
        G.menu = (Menu){.page = DRIVE};
        game_clear_controls();
    } else if (G.menu.page == SUMMARY) {
        game_home();
    } else if (G.menu.page != HOME) {
        G.menu = (Menu){.page = G.menu.parent, .row = G.menu.parentRow};
    }
    pd_sound_play(SFX_BACK, .45f, 1);
}

static void confirm(ConfirmAction action)
{
    if (G.menu.page == DRIVE) pause();
    open_page(CONFIRM);
    G.menu.action = action;
}

void game_focus(bool focused)
{
    G.focused = focused;
    if (!focused) {
        game_clear_controls();
        if (running()) pause();
    }
}

void game_resize(int w, int h)
{
    G.W = w;
    G.H = h;
    if (!game_fits() && running()) pause();
}

static void adjust(int direction)
{
    int n = G.menu.row;
    if (G.menu.page == HOME && n < MODES) {
        G.profile.level = (Level)cycle(G.profile.level + direction, LEVELS);
        G.dirty = true;
    } else if (G.menu.page == SETTINGS) {
        int id = menu_setting(n);
        if (n == 0) {
            G.menu.tab = cycle(G.menu.tab + direction, ARRAY_COUNT(page_start) - 1);
        } else if (id >= 0) {
            int v = opt((Option)id) + direction;
            int limit = settings[id].limit;
            if (limit == 10) v = v < 0 ? 0 : (v > limit ? limit : v);
            else v = cycle(v, limit + 1);
            G.profile.option[id] = v;
            G.dirty = true;
        }
    } else if (G.menu.page == GARAGE || G.menu.page == CONFIRM ||
               G.menu.page == SUMMARY) {
        G.menu.row = cycle(n + direction, menu_count());
    }
    pd_sound_play(SFX_MOVE, .42f, 1);
}

static void choose(void)
{
    int n = G.menu.row;
    switch (G.menu.page) {
    case HOME:
        if (n < MODES) {
            uint32_t seed = n == TOUR ? TOUR_SEED : road_hash(++G.sessionSeed);
            game_start((Mode)n, seed);
            return;
        }
        if (n == 2) open_page(GARAGE);
        if (n == 3) open_page(GUIDE);
        if (n == 4) open_page(SETTINGS);
        if (n == 5) confirm(QUIT);
        break;
    case PAUSE:
        if (n == 0) { back(); return; }
        if (n == 1) confirm(RESTART);
        if (n == 2) open_page(GUIDE);
        if (n == 3) open_page(SETTINGS);
        if (n == 4) confirm(ABANDON);
        if (n == 5) confirm(QUIT);
        break;
    case SUMMARY:
        if (n == 0) { game_start(G.mode, G.seed); return; }
        if (n == 1) game_home();
        if (n == 2) confirm(QUIT);
        break;
    case GARAGE:
        if (G.menu.tab || n > PAINTS) { back(); return; }
        if (n == PAINTS) { garage_tab(); break; }
        if (!paint_open(n)) { pd_sound_play(SFX_BACK, .5f, .72f); return; }
        G.profile.paint = n;
        G.dirty = true;
        break;
    case GUIDE: back(); return;
    case SETTINGS:
        if (n == menu_count() - 1) back();
        else adjust(1);
        return;
    case CONFIRM:
        if (!n) { back(); return; }
        if (G.menu.action == RESTART) { game_start(G.mode, G.seed); return; }
        if (G.menu.action == QUIT) {
            game_home();
            G.quit = true;
            return;
        }
        game_home();
        break;
    case DRIVE: return;
    }
    pd_sound_play(SFX_ACCEPT, .52f, 1);
}

void game_key(int key)
{
    if (G.quit || !G.focused) return;
    if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
    if (key == 'm') {
        G.profile.option[OPT_MUTE] ^= 1;
        G.muteTicks = 70;
        G.dirty = true;
        return;
    }
    if (!game_fits() && !(G.menu.page == CONFIRM && G.menu.action == QUIT)) {
        if (key == 'q') {
            if (G.phase == FINISHING) G.phase = RESULTS;
            G.menu = (Menu){.page = G.phase == DRIVING ? PAUSE :
                                   G.phase == RESULTS ? SUMMARY : HOME};
            confirm(QUIT);
        }
        return;
    }
    if (G.phase == FINISHING) {
        if (key != KEY_ESC && key != KEY_ENTER && key != 'q') return;
        G.phase = RESULTS;
        G.menu = (Menu){.page = SUMMARY};
        if (key != 'q') return;
    }
    if (key == 'q' && (G.menu.page == DRIVE || G.menu.page == HOME ||
                       G.menu.page == PAUSE || G.menu.page == SUMMARY)) {
        confirm(QUIT);
        return;
    }
    if (G.menu.page == DRIVE) {
        /* Legacy terminals send presses only. Keep independent short
         * latches so two controls can overlap even without key-up events. */
        if (key == KEY_ESC || key == 'p') {
            pause();
            pd_sound_play(SFX_BACK, .45f, 1);
        }
        if (key == 'w' || key == KEY_UP) G.gasTicks = 8;
        if (key == 's' || key == KEY_DOWN) G.brakeTicks = 7;
        if (key == 'a' || key == KEY_LEFT) G.leftTicks = 6;
        if (key == 'd' || key == KEY_RIGHT) G.rightTicks = 6;
        if (key == ' ') G.boostTicks = 7;
        return;
    }
    if (key == KEY_ESC || key == KEY_BACKSPACE || (key == 'p' && G.menu.page == PAUSE)) {
        back();
    } else if (key == KEY_ENTER || (key == ' ' && G.menu.page == HOME && G.menu.row < MODES)) {
        choose();
    } else if (key == KEY_TAB && G.menu.page == SETTINGS) {
        G.menu.row = 0;
        adjust(1);
    } else if (key == KEY_TAB && G.menu.page == GARAGE) {
        garage_tab();
        pd_sound_play(SFX_MOVE, .42f, 1);
    } else if (key == KEY_UP || key == 'w' || key == KEY_DOWN || key == 's') {
        int step = key == KEY_UP || key == 'w' ? -1 : 1;
        G.menu.row = cycle(G.menu.row + step, menu_count());
        pd_sound_play(SFX_MOVE, .45f, 1);
    } else if (key == KEY_LEFT || key == 'a') adjust(-1);
    else if (key == KEY_RIGHT || key == 'd') adjust(1);
}

int game_key_from_event(const kittykb_event *event)
{
    if (event->key == 3u || event->modifiers & (KITTYKB_MOD_CTRL | KITTYKB_MOD_ALT |
        KITTYKB_MOD_SUPER | KITTYKB_MOD_META | KITTYKB_MOD_HYPER)) return -1;
    const char *letters = "admpqsw";
    for (const char *p = letters; *p; ++p)
        if (kittykb_event_matches_key(event, (uint32_t)*p) ||
            kittykb_event_matches_key(event, (uint32_t)(*p - 'a' + 'A')))
            return *p;
    switch (event->key) {
    case KITTYKB_KEY_ENTER: case KITTYKB_KEY_KP_ENTER: return KEY_ENTER;
    case KITTYKB_KEY_BACKSPACE: return KEY_BACKSPACE;
    case KITTYKB_KEY_TAB: return KEY_TAB;
    case KITTYKB_KEY_PAUSE: return 'p';
    case KITTYKB_KEY_ESCAPE: return KEY_ESC;
    case KITTYKB_KEY_UP: return KEY_UP;
    case KITTYKB_KEY_DOWN: return KEY_DOWN;
    case KITTYKB_KEY_RIGHT: return KEY_RIGHT;
    case KITTYKB_KEY_LEFT: return KEY_LEFT;
    case ' ': return ' ';
    default: return -1;
    }
}
