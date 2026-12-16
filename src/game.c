#include "pleb_driver.h"
#include "road.h"

#include <math.h>
#include <string.h>

GameState G;

const char *const mode_names[MODES] = {"Coast Tour", "Endless"};
const char *const level_names[LEVELS] = {"Cruise", "Sport", "Pro"};
const char *const paint_names[PAINTS] = {
    "Ignition", "Glacier", "Lagoon", "Orchid", "Citrus", "Midnight", "Trophy"
};
const uint32_t paint_colors[PAINTS] = {
    0xf33537, 0xe6eff7, 0x12cfbc, 0xbb69ec, 0xff7425, 0x4665cb, 0xffc52d
};
const char *const paint_goals[PAINTS] = {
    "Factory red", "Factory white", "Reach the first gate", "Chain 8 passes",
    "Finish a tour", "Drive 6 km in Endless", "Win a gold medal"
};

int gate_seconds(void)
{
    if (G.mode == ENDLESS || G.profile.level == CRUISE) return 0;
    return G.profile.level == PRO ? 27 : 32;
}

int medal_target(int rank)
{
    /* Finish for bronze. Sport and Pro also have silver and gold times. */
    if (rank == 3) return 101 * TICK_HZ;
    if (rank == 2) return 114 * TICK_HZ;
    return 0;
}

int medal(int ticks)
{
    if (ticks <= 0) return 0;
    if (ticks <= medal_target(3)) return 3;
    if (ticks <= medal_target(2)) return 2;
    return 1;
}

bool paint_open(int index)
{
    const Profile *p = &G.profile;
    switch (index) {
    case 0: case 1: return true;
    case 2:
        for (int m = 0; m < MODES; ++m)
            for (int l = 0; l < LEVELS; ++l)
                if (p->records[m][l].meters >= LEG_METERS) return true;
        break;
    case 3: return p->bestChain >= 8;
    case 4: return p->finishes > 0;
    case 5:
        for (int l = 0; l < LEVELS; ++l)
            if (p->records[ENDLESS][l].meters >= TOUR_METERS) return true;
        break;
    case 6:
        return medal(p->records[TOUR][SPORT].time) == 3 ||
               medal(p->records[TOUR][PRO].time) == 3;
    }
    return false;
}

static unsigned paints(void)
{
    unsigned mask = 0;
    for (int i = 0; i < PAINTS; ++i)
        if (paint_open(i)) mask |= 1u << i;
    return mask;
}

static void improve(int *value, int current)
{
    if (current > *value) {
        *value = current < MAX_RECORD ? current : MAX_RECORD;
        G.dirty = true;
    }
}

/* Bank partial progress as well as finishes, even on a deliberate restart. */
static void bank_run(void)
{
    unsigned before = paints();
    Profile *p = &G.profile;
    Record *r = &p->records[G.mode][p->level];
    if (G.score > r->score) G.newRecord = true;
    improve(&r->score, G.score);
    improve(&r->meters, (int)G.distance);
    improve(&p->bestChain, G.bestChain);
    improve(&p->bestAir, G.jumps);
    if (G.mode == TOUR && G.outcome == COMPLETED) {
        improve(&p->finishes, p->finishes + 1);
        if (r->time == 0 || G.ticks < r->time) {
            r->time = G.ticks;
            G.newTime = true;
            G.dirty = true;
        }
    }
    G.unlocked |= paints() & ~before;
}

static uint32_t random_next(void)
{
    uint32_t x = G.rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return G.rng = x;
}

float vehicle_half_width(Vehicle type)
{
    return type == TRUCK ? 1.17f : (type == VAN ? 1.03f : .94f);
}

float vehicle_half_length(Vehicle type)
{
    return type == TRUCK ? 3.6f : (type == VAN ? 2.55f : 2.06f);
}

float traffic_x(const Traffic *t)
{
    return t->lane * road_at(G.distance + t->z).half * (2.f / 3);
}

static void spawn_vehicle(float z, int lane, float speed, bool single)
{
    static const uint32_t colors[] = {
        0x3891e0, 0xfcb132, 0xe0e6ef, 0x40cfa1, 0xb693f0, 0xf77148, 0x59bfe4
    };
    for (int i = 0; i < MAX_TRAFFIC; ++i) {
        Traffic *t = &G.traffic[i];
        if (t->active) continue;
        unsigned type = random_next() % 10;
        *t = (Traffic){
            .active = true, .z = z, .lane = lane, .group = G.nextGroup,
            .speed = speed, .cruise = speed,
            .type = single && type < 2 ? TRUCK : (type < 4 ? VAN : COUPE),
            .color = colors[random_next() % ARRAY_COUNT(colors)]
        };
        return;
    }
}

static void fill_traffic(void)
{
    float furthest = 0;
    for (int i = 0; i < MAX_TRAFFIC; ++i)
        if (G.traffic[i].active && G.traffic[i].z > furthest)
            furthest = G.traffic[i].z;

    while (furthest < 355.f) {
        bool opener = G.nextGroup == 0 && G.distance < 10;
        float z = opener ? 155.f : fmaxf(145.f, furthest + G.waveGap);
        if (G.mode == TOUR && z + G.distance > TOUR_METERS) break;

        int lane = opener ? -1 : (int)(random_next() % 3) - 1;
        float speed = 16 + random_next() % 10;
        int heat = G.leg < 6 ? G.leg : 6;
        int chance = 7 + 4 * heat + 9 * G.profile.level;
        bool pair = G.nextGroup >= 3 && (int)(random_next() % 100) < chance;
        spawn_vehicle(z, lane, speed, !pair);
        if (pair) {
            int other = (lane + 2 + (int)(random_next() % 2)) % 3 - 1;
            spawn_vehicle(z + 2, other, speed, false);
        }
        ++G.nextGroup;
        G.waveGap = 111.f - G.profile.level * 15.f - heat * 4.f + random_next() % 40;
        furthest = z;
    }
}

void game_clear_controls(void)
{
    G.held = (Controls){0};
    G.gasTicks = G.brakeTicks = G.leftTicks = G.rightTicks = G.boostTicks = 0;
}

static void reset_run(void)
{
    if (G.phase == DRIVING) bank_run();
    G = (GameState){
        .W = G.W, .H = G.H, .profile = G.profile, .readOnly = G.readOnly,
        .sessionSeed = G.sessionSeed, .focused = G.focused, .dirty = G.dirty,
        .mode = G.mode, .car = {.health = 100, .boost = 100}
    };
}

void game_home(void)
{
    reset_run();
    G.menu = (Menu){.page = HOME, .row = G.mode};
    road_init(TOUR_SEED);
}

void game_init(int w, int h, uint32_t seed)
{
    G = (GameState){.W = w, .H = h, .sessionSeed = seed, .focused = true};
    profile_defaults(&G.profile);
    game_home();
}

void game_start(Mode mode, uint32_t seed)
{
    reset_run();
    G.phase = DRIVING;
    G.mode = mode;
    G.seed = G.rng = seed ? seed : TOUR_SEED;
    G.car.speed = 17.f;
    G.remaining = (gate_seconds() + 10) * TICK_HZ;
    road_init(G.seed);
    fill_traffic();
    pd_sound_play(SFX_GO, .55f, 1.f);
}

static void finish(Outcome outcome)
{
    G.outcome = outcome;
    G.phase = FINISHING;
    G.car.boosting = false;
    game_clear_controls();
    bank_run();
    if (outcome == WRECKED) pd_sound_play(PD_SOUND_CRASH, .85f, 1);
    else pd_sound_play(outcome == COMPLETED ? SFX_FINISH : SFX_BACK, .68f, 1);
}

static void notice(Notice kind, int reward, int duration)
{
    if (G.noticeTicks > 0 && G.notice == GATE && kind != HIT) return;
    G.notice = kind;
    G.reward = reward;
    G.noticeTicks = duration;
}

static void earn(int points)
{
    G.bonus += points;
    if (G.bonus > MAX_RECORD) G.bonus = MAX_RECORD;
}

static void refill(float amount)
{
    G.car.boost = fminf(100, G.car.boost + amount);
}

static void break_chain(void)
{
    G.chain = G.chainTicks = 0;
}

static void pass_vehicle(Traffic *t)
{
    t->passed = true;
    if (t->hit || G.car.grace > 0 || G.car.shoulder) return;
    bool close = !G.car.airborne &&
        fabsf(traffic_x(t) - G.car.x) < vehicle_half_width(t->type) + 1.75f;
    ++G.passes;
    if (close) ++G.nearPasses;
    ++G.chain;
    G.chainTicks = 5 * TICK_HZ;
    if (G.chain > G.bestChain) G.bestChain = G.chain;
    int points = (close ? 100 : 35) * (G.chain > 5 ? 5 : G.chain);
    earn(points);
    refill(close ? 14 : 6);
    notice(close ? CLOSE_PASS : PASS, points, 53);
    pd_sound_play(SFX_PASS, close ? .6f : .24f, close ? 1.35f : 1);
}

static void impact(Traffic *t)
{
    Car *c = &G.car;
    float hit = t->type == TRUCK ? 41 : (t->type == VAN ? 34 : 29);
    if (G.profile.level == CRUISE) hit *= .48f;
    if (G.profile.level == PRO) hit *= 1.18f;
    c->health = fmaxf(0, c->health - hit);
    c->speed = fmaxf(t->speed * .9f, c->speed * .56f);
    c->boosting = false;
    c->grace = 1.35f;
    c->boostDelay = 1.1f;
    t->hit = true;
    G.sparkSide = t->lane == 0 ? (c->x > 0 ? -1 : 1) : (float)t->lane;
    if (!t->lane) {
        for (int i = 0; i < MAX_TRAFFIC; ++i) {
            const Traffic *mate = &G.traffic[i];
            if (mate->active && mate != t && mate->group == t->group)
                G.sparkSide = (float)-mate->lane;
        }
    }
    c->sideSpeed = -G.sparkSide * 5;
    G.shake = 1;
    G.sparks = 26;
    break_chain();
    notice(HIT, (int)roundf(hit), TICK_HZ);
    if (c->health > 0)
        pd_sound_play(PD_SOUND_TRAFFIC_IMPACT, .76f, t->type == TRUCK ? .82f : 1);
}

static bool clears_roof(const Traffic *t)
{
    if (!G.car.airborne) return false;
    /* Use the roof height at the other axle, including a raised ramp.
     * The underside of the coupe sits 14 cm above the wheel contact. */
    static const float height[] = {1.51f, 2.18f, 3.39f};
    float road = ramp_lift(G.distance+t->z,traffic_x(t));
    return G.car.lift + .14f > height[t->type] + road;
}

/* Pack mates hold two distinct lanes. A faster pack matches the slower
 * pack ahead before it can close the last escape lane. */
static void advance_traffic(float travel)
{
    Car *c = &G.car;
    for (int i = 0; i < MAX_TRAFFIC; ++i) {
        Traffic *t = &G.traffic[i];
        if (!t->active) continue;
        float target = t->cruise;
        for (int j = 0; j < MAX_TRAFFIC; ++j) {
            Traffic *lead = &G.traffic[j];
            float gap = lead->z - t->z;
            if (lead->active && lead->group != t->group && gap > 0 && gap < 70)
                target = fminf(target, lead->speed + fmaxf(0, gap - 54) * .24f);
        }
        t->speed = target;
    }
    for (int i = 0; i < MAX_TRAFFIC; ++i) {
        Traffic *t = &G.traffic[i];
        if (!t->active) continue;
        float old = t->z;
        t->z += t->speed * TICK_DT - travel;
        float reach = vehicle_half_length(t->type) + 1.85f;
        if (t->hit) ++t->hitTicks;
        if (t->z < -14 || t->z > 520 || t->hitTicks >= 54 ||
            (t->passed && t->z >= -reach)) {
            t->active = false;
            continue;
        }
        if (t->passed || t->hit) continue;
        if (t->z < -reach) {
            if (old >= -reach) pass_vehicle(t);
        } else if (t->z < reach && c->grace <= 0 &&
                   fabsf(traffic_x(t) - c->x) < vehicle_half_width(t->type) + .78f &&
                   !clears_roof(t))
            impact(t);
    }
    fill_traffic();
}

float corner_pull(double z, float speed)
{
    /* Road-relative tyre slip grows with lateral acceleration. Backing
     * off lets the car settle without dragging it to a fixed lane. */
    static const float slip[LEVELS] = {.060f, .132f, .172f};
    float pull = road_at(z).bend * speed * speed * slip[G.profile.level];
    return clampf(pull, -6.1f, 6.1f);
}

static void drive_engine(Controls input, Road road)
{
    Car *c = &G.car;
    c->braking = input.brake;
    c->throttle = (input.accel || opt(OPT_THROTTLE)) && !input.brake;
    float oldSpeed = c->speed;
    bool wasBoosting = c->boosting;
    c->boosting = input.boost && !c->braking && !c->shoulder &&
                  c->speed > 8 && c->boost > (wasBoosting ? 0 : 7) &&
                  c->grace < 1.f;

    if (c->boosting) {
        c->boost = fmaxf(0, c->boost - 26 * TICK_DT);
        c->boostDelay = .9f;
        if (!wasBoosting) pd_sound_play(PD_SOUND_BOOST, .5f, 1.f);
    } else if (c->boostDelay > 0) {
        c->boostDelay -= TICK_DT;
    } else if (!c->shoulder && !c->airborne && c->speed > 8) {
        refill((c->throttle ? 2.2f : 4.f) * TICK_DT);
    }

    float v = c->speed;
    float drag = 1.35f + .00138f * v * v;
    float power = c->throttle ? 13.5f - .127f * v : 0;
    float force = power - drag - 13.f * road.slope;
    if (v > 58 && !c->boosting) force -= (v - 58) * .95f;
    if (c->braking) force -= 24;
    if (c->shoulder) force -= 7 + .32f * v;
    if (c->airborne) force *= .21f;
    if (c->boosting) force += 21;
    c->speed = clampf(v + force * TICK_DT, 0, 76);
    if (!c->throttle && !c->boosting && c->speed < .18f) c->speed = 0;
    c->pitch += ((c->speed - oldSpeed) * .085f - c->pitch) * .15f;
}

static void drive_steering(Controls input, Road road)
{
    Car *c = &G.car;
    static const float response[] = {.81f, 1.f, 1.18f};
    float turn = (float)input.right - input.left;
    float sense = response[opt(OPT_STEER)];
    float rate = turn * c->steer < 0 || turn == 0 ? .30f : .17f * sense;
    c->steer += (turn - c->steer) * rate;
    float v = c->speed;
    float grip = c->shoulder ? .81f : 1;
    float slip = corner_pull(G.distance, v);
    float lateral = c->steer * (7.7f + v * .031f) * sense * grip;
    lateral -= slip * (c->braking ? .55f : 1);
    if (c->shoulder) lateral -= copysignf(2.7f, c->x);
    float slow = clampf(v / 12.f, 0, 1);
    c->sideSpeed += (lateral * slow - c->sideSpeed) * (c->airborne ? .047f : .23f);
    c->x += c->sideSpeed * TICK_DT;
    c->yaw += ((c->sideSpeed * .013f + c->steer * .062f) - c->yaw) * .19f;
    c->roll += ((-.057f * c->steer - slip * .012f) - c->roll) * .12f;
    float edge = road.half - .38f;
    c->x = clampf(c->x, -edge - 1.3f, edge + 1.3f);
    c->shoulder = !c->airborne && fabsf(c->x) > edge;
    if (c->shoulder && v > 2) {
        break_chain();
        float wear = (fabsf(c->x) - edge) * (G.profile.level == CRUISE ? .06f : .18f);
        c->health = fmaxf(0, c->health - wear * v * TICK_DT);
        G.shake = fmaxf(G.shake, .18f * slow);
    }
}

static void drive_air(double previous)
{
    Car *c = &G.car;
    Ramp r = road_ramp(previous);
    if (!c->airborne && previous < r.z && G.distance >= r.z &&
        c->speed >= 28 && ramp_lift(r.z, c->x) > 0) {
        c->airborne = true;
        c->lift = RAMP_HEIGHT;
        c->vy = 6.3f + .065f * c->speed;
        c->airTime = 0;
        pd_sound_play(PD_SOUND_JUMP_TAKEOFF, .56f, .98f);
    }
    if (!c->airborne) return;
    c->airTime += TICK_DT;
    c->vy -= 18 * TICK_DT;
    c->lift += c->vy * TICK_DT;
    c->pitch = c->vy * .014f;
    if (c->lift <= 0) {
        c->lift = c->vy = 0;
        c->airborne = false;
        G.shake = .46f;
        pd_sound_play(PD_SOUND_JUMP_LANDING, .66f, .97f);
        if (fabsf(c->x) <= road_at(G.distance).half - .38f) {
            ++G.jumps;
            int points = 100 + (int)(c->airTime * 120);
            earn(points);
            refill(18);
            notice(LANDING, points, 65);
        }
    }
}

static void tick_driving(void)
{
    if (G.ticks < MAX_RECORD) ++G.ticks;
    Car *c = &G.car;
    Controls input = G.held;
#define LATCH(key, timer) if (G.timer > 0) { input.key = true; --G.timer; }
    LATCH(accel, gasTicks)
    LATCH(brake, brakeTicks)
    LATCH(left, leftTicks)
    LATCH(right, rightTicks)
    LATCH(boost, boostTicks)
#undef LATCH
    if (G.noticeTicks > 0 && --G.noticeTicks == 0) G.notice = NOTICE_NONE;
    if (G.chainTicks > 0 && --G.chainTicks == 0) break_chain();
    c->grace = fmaxf(0, c->grace - TICK_DT);
    Road road = road_at(G.distance);
    drive_engine(input, road);
    drive_steering(input, road);
    double previous = G.distance;
    float travel = c->speed * TICK_DT;
    G.distance += travel;
    drive_air(previous);
    advance_traffic(travel);

    if (gate_seconds() && --G.remaining <= 5 * TICK_HZ &&
        G.remaining > 0 && G.remaining % TICK_HZ == 0)
        pd_sound_play(SFX_WARNING, .48f, 1);
    if (G.mode == TOUR && G.distance > TOUR_METERS) G.distance = TOUR_METERS;
    G.score = (int)G.distance + G.bonus;
    if (G.score > MAX_RECORD) G.score = MAX_RECORD;

    if (c->health <= 0) {
        finish(WRECKED);
    } else if (G.distance >= (G.leg + 1) * LEG_METERS) {
        ++G.leg;
        if ((G.mode == TOUR && G.leg == DISTRICTS) || G.distance >= MAX_RECORD) {
            finish(COMPLETED);
            return;
        }
        if (gate_seconds()) G.remaining += gate_seconds() * TICK_HZ;
        c->health = fminf(100, c->health + (G.profile.level == PRO ? 12 : 20));
        refill(30);
        notice(GATE, gate_seconds(), 126);
        bank_run();
        pd_sound_play(SFX_GATE, .64f, 1);
    } else if (gate_seconds() && G.remaining <= 0) {
        finish(TIMED_OUT);
    }
}

void game_tick(void)
{
    if (G.muteTicks > 0) --G.muteTicks;
    if (showroom_active())
        G.uiTicks = (G.uiTicks + 1) % (TICK_HZ * 3600);
    if (G.menu.page == DRIVE) {
        G.shake *= .9f;
        if (G.sparks > 0) --G.sparks;
        if (G.phase == DRIVING) tick_driving();
        else if (G.phase == FINISHING && ++G.endTicks >= 54) {
            G.phase = RESULTS;
            G.menu = (Menu){.page = SUMMARY};
        }
    }
    pd_sound_update();
}
