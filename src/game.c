#include "pleb_driver.h"
#include "terrain3d.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

GameState G;

float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void frand_seed(uint32_t seed)
{
    G.rng = seed ? seed : 0x6d2b79f5u;
}

float frandf(void)
{
    uint32_t x = G.rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    G.rng = x;
    return (x >> 8) * (1.0f / 16777216.0f);
}

float road_center(float z)
{
    return terrain3d_road_center(z);
}

float road_half_width(float z)
{
    (void)z;
    return terrain3d_road_half_width();
}

float road_curve(float z)
{
    return (road_center(z + 5.0f) - road_center(z - 5.0f)) * 0.1f;
}

float ramp_height(float z)
{
    float rise = terrain3d_road_height(z + 9.0f) - terrain3d_road_height(z - 5.0f);
    return clampf(rise * 0.45f, 0.0f, 3.2f);
}

bool road_has_ramp(float z)
{
    return ramp_height(z) > 0.08f;
}

float game_safe_speed(void)
{
    return G.car.boosting ? 245.0f : 215.0f;
}

static void reset_arrays(void)
{
    memset(G.traffic, 0, sizeof G.traffic);
    memset(G.particles, 0, sizeof G.particles);
    memset(G.speedLines, 0, sizeof G.speedLines);
}

static void add_particle(float x, float y, float vx, float vy,
                         float life, float size, uint32_t color)
{
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &G.particles[i];
        if (p->active) continue;
        p->active = true;
        p->x = x;
        p->y = y;
        p->vx = vx;
        p->vy = vy;
        p->life = life;
        p->maxLife = life;
        p->size = size;
        p->color = color;
        return;
    }
}

static void add_screen_burst(float x, float y, int count, uint32_t color)
{
    for (int i = 0; i < count; i++) {
        float a = frandf() * 6.2831853f;
        float sp = 70.0f + frandf() * 260.0f;
        add_particle(x, y, cosf(a) * sp, sinf(a) * sp,
                     0.35f + frandf() * 0.75f,
                     2.0f + frandf() * 5.0f, color);
    }
}

static void add_speed_line(void)
{
    for (int i = 0; i < MAX_SPEED_LINES; i++) {
        SpeedLine *s = &G.speedLines[i];
        if (s->active) continue;
        s->active = true;
        s->x = frandf() * G.W;
        s->y = G.H * (0.28f + frandf() * 0.45f);
        s->length = 18.0f + frandf() * 60.0f;
        s->life = 0.15f + frandf() * 0.10f;
        return;
    }
}

static uint32_t traffic_color_for_type(int type)
{
    static const uint32_t colors[] = {
        0xe44736, 0x39a4ff, 0xf4c542, 0x2dd4bf, 0xf97316, 0xd946ef
    };
    if (type == TRAFFIC_TRUCK) return 0x6bd4ff;
    if (type == TRAFFIC_BARRIER) return 0xffb000;
    return colors[(int)(frandf() * 6.0f) % 6];
}

static Traffic *free_traffic(void)
{
    for (int i = 0; i < MAX_TRAFFIC; i++)
        if (!G.traffic[i].active) return &G.traffic[i];
    return NULL;
}

static void spawn_one(float z)
{
    Traffic *t = free_traffic();
    if (!t) return;

    float r = frandf();
    int type = r < 0.72f ? TRAFFIC_CAR : (r < 0.90f ? TRAFFIC_TRUCK : TRAFFIC_BARRIER);
    static const float lanes[] = { -5.6f, 0.0f, 5.6f };
    float lane = lanes[(int)(frandf() * 3.0f) % 3];
    if (type == TRAFFIC_BARRIER)
        lane = (frandf() < 0.5f ? -3.0f : 3.0f);

    float half = road_half_width(z);
    memset(t, 0, sizeof *t);
    t->active = true;
    t->z = z;
    t->x = clampf(lane + (frandf() - 0.5f) * 0.35f, -half + 0.9f, half - 0.9f);
    t->type = type;
    t->w = type == TRAFFIC_TRUCK ? 1.55f : (type == TRAFFIC_BARRIER ? 2.3f : 1.25f);
    t->h = type == TRAFFIC_TRUCK ? 1.65f : (type == TRAFFIC_BARRIER ? 0.75f : 1.05f);
    t->color = traffic_color_for_type(type);
}

static void spawn_until(float ahead)
{
    if (G.lastSpawnZ < G.car.distance + 100.0f)
        G.lastSpawnZ = G.car.distance + 100.0f;

    while (G.lastSpawnZ < G.car.distance + ahead) {
        G.lastSpawnZ += 72.0f + frandf() * 70.0f;
        spawn_one(G.lastSpawnZ);
        if (frandf() < 0.08f)
            spawn_one(G.lastSpawnZ + 6.0f + frandf() * 12.0f);
    }
}

static void trigger_crash(const char *reason)
{
    if (G.state != GS_PLAYING) return;
    if (getenv("PD_DEBUG"))
        fprintf(stderr, "crash: %s dist=%.1f x=%.2f speed=%.1f hp=%.1f\n",
                reason, G.car.distance, G.car.x, G.car.speed, G.car.health);
    G.state = GS_CRASHED;
    G.car.crashed = true;
    G.crashTimer = 0.0f;
    G.cameraShake = 24.0f;
    G.screenFlash = 1.0f;
    if (G.score > G.bestScore) G.bestScore = G.score;
    add_screen_burst(G.W * 0.5f, G.H * 0.74f, 70, 0xffb000);
    add_screen_burst(G.W * 0.5f, G.H * 0.74f, 35, 0xffffff);
}

void game_reset_to_title(void)
{
    G.state = GS_TITLE;
    G.car.x = 0.0f;
    G.car.speed = 0.0f;
    G.car.distance = 0.0f;
    G.car.boost = 100.0f;
    G.car.health = 100.0f;
    G.car.steer = 0.0f;
    G.car.sideSpeed = 0.0f;
    G.car.yaw = G.car.pitch = G.car.roll = 0.0f;
    G.car.y = G.car.vy = G.car.airTime = 0.0f;
    G.car.airborne = false;
    G.car.boosting = false;
    G.car.crashed = false;
    G.holdAccel = G.holdBrake = G.holdLeft = G.holdRight = G.holdBoost = 0.0f;
    G.crashTimer = 0.0f;
    G.cameraShake = 0.0f;
    G.screenFlash = 0.0f;
    G.score = 0;
    G.bonusScore = 0;
    G.combo = 0;
    G.lastSpawnZ = 0.0f;
    G.lastRampZ = -999.0f;
    reset_arrays();
}

void game_start_run(void)
{
    reset_arrays();
    G.state = GS_PLAYING;
    G.car.x = 0.0f;
    G.car.speed = 52.0f;
    G.car.distance = 0.0f;
    G.car.boost = 100.0f;
    G.car.health = 100.0f;
    G.car.steer = 0.0f;
    G.car.sideSpeed = 0.0f;
    G.car.yaw = G.car.pitch = G.car.roll = 0.0f;
    G.car.y = G.car.vy = G.car.airTime = 0.0f;
    G.car.airborne = false;
    G.car.boosting = false;
    G.car.crashed = false;
    G.score = 0;
    G.bonusScore = 0;
    G.combo = 0;
    G.crashTimer = 0.0f;
    G.cameraShake = 0.0f;
    G.screenFlash = 0.0f;
    G.lastSpawnZ = 110.0f;
    G.lastRampZ = -999.0f;
    spawn_until(720.0f);
}

void game_init(int w, int h, uint32_t seed)
{
    memset(&G, 0, sizeof G);
    G.W = w;
    G.H = h;
    frand_seed(seed);
    terrain3d_generate(seed);
    G.roadSeed = 5000.0f * frandf() + 100.0f;
    game_reset_to_title();
}

void game_shutdown(void)
{
}

static void tick_holds(void)
{
    if (G.holdAccel > 0) G.holdAccel -= TICK_DT;
    if (G.holdBrake > 0) G.holdBrake -= TICK_DT;
    if (G.holdLeft > 0) G.holdLeft -= TICK_DT;
    if (G.holdRight > 0) G.holdRight -= TICK_DT;
    if (G.holdBoost > 0) G.holdBoost -= TICK_DT;
    if (G.holdAccel < 0) G.holdAccel = 0;
    if (G.holdBrake < 0) G.holdBrake = 0;
    if (G.holdLeft < 0) G.holdLeft = 0;
    if (G.holdRight < 0) G.holdRight = 0;
    if (G.holdBoost < 0) G.holdBoost = 0;
}

static void update_particles(void)
{
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &G.particles[i];
        if (!p->active) continue;
        p->life -= TICK_DT;
        if (p->life <= 0.0f) {
            p->active = false;
            continue;
        }
        p->vy += 210.0f * TICK_DT;
        p->x += p->vx * TICK_DT;
        p->y += p->vy * TICK_DT;
        p->vx *= 0.985f;
        p->vy *= 0.985f;
    }

    for (int i = 0; i < MAX_SPEED_LINES; i++) {
        SpeedLine *s = &G.speedLines[i];
        if (!s->active) continue;
        s->life -= TICK_DT;
        s->y += (180.0f + G.car.speed * 1.35f) * TICK_DT;
        if (s->life <= 0.0f || s->y > G.H + s->length)
            s->active = false;
    }
}

static void update_traffic(void)
{
    for (int i = 0; i < MAX_TRAFFIC; i++) {
        Traffic *t = &G.traffic[i];
        if (!t->active) continue;
        float rel = t->z - G.car.distance;
        if (rel < -40.0f) {
            t->active = false;
            continue;
        }
        if (!t->passed && rel < -2.0f) {
            t->passed = true;
            G.combo++;
            G.bonusScore += 25 + G.combo * 3;
        }
    }
}

static void update_driving(void)
{
    CarState *c = &G.car;
    tick_holds();

    bool accel = G.heldControls ? G.heldAccel : G.holdAccel > 0.0f;
    bool brake = G.heldControls ? G.heldBrake : G.holdBrake > 0.0f;
    bool left = G.heldControls ? G.heldLeft : G.holdLeft > 0.0f;
    bool right = G.heldControls ? G.heldRight : G.holdRight > 0.0f;
    bool boostDown = G.heldControls ? G.heldBoost : G.holdBoost > 0.0f;
    bool boost = boostDown && c->boost > 0.5f && c->speed > 35.0f;
    c->boosting = boost;

    float throttle = accel ? 1.0f : 0.0f;
    float brakePower = brake ? 1.0f : 0.0f;
    float steerTarget = 0.0f;
    if (left) steerTarget -= 1.0f;
    if (right) steerTarget += 1.0f;

    c->steer += (steerTarget - c->steer) * clampf(10.0f * TICK_DT, 0.0f, 1.0f);
    if (!left && !right)
        c->steer *= 0.92f;

    float worldX = road_center(c->distance) + c->x;
    float ground = terrain3d_height(worldX, c->distance);
    float groundAhead = terrain3d_height(road_center(c->distance + 9.0f) + c->x,
                                         c->distance + 9.0f);
    float slope = clampf((groundAhead - ground) / 9.0f, -0.55f, 0.55f);
    float half = road_half_width(c->distance);
    float roadOff = fabsf(c->x) - half;
    bool onRoad = roadOff <= 0.0f;
    float grip = onRoad ? 1.0f : clampf(0.50f - roadOff * 0.035f, 0.22f, 0.55f);
    float drag = c->airborne ? 0.025f : (onRoad ? 0.088f : 0.190f);
    float engine = onRoad ? 90.0f : 58.0f;
    float slopeAccel = -slope * 70.0f;

    c->speed += (engine * throttle + 145.0f * (boost ? 1.0f : 0.0f) -
                 170.0f * brakePower + slopeAccel) * TICK_DT;
    c->speed -= c->speed * drag * TICK_DT;
    c->speed = clampf(c->speed, 0.0f, game_safe_speed());

    if (boost) c->boost -= 34.0f * TICK_DT;
    else c->boost += (c->speed < 170.0f ? 9.5f : 5.0f) * TICK_DT;
    c->boost = clampf(c->boost, 0.0f, 100.0f);

    float oldDistance = c->distance;
    c->distance += c->speed * TICK_DT;

    float curveDelta = road_center(c->distance) - road_center(oldDistance);
    c->x -= curveDelta * 0.78f;
    float steerPower = (5.4f + c->speed * 0.052f) * grip;
    if (c->airborne) steerPower *= 0.18f;
    c->sideSpeed += c->steer * steerPower * TICK_DT;
    c->sideSpeed -= c->sideSpeed * (c->airborne ? 0.45f : (3.9f * grip + 0.65f)) * TICK_DT;
    c->sideSpeed = clampf(c->sideSpeed, -22.0f, 22.0f);
    c->x += c->sideSpeed * TICK_DT;

    half = road_half_width(c->distance);
    float off = fabsf(c->x) - half;
    if (off > 0.0f && !c->airborne) {
        c->health -= (4.5f + off * 9.0f + fabsf(c->sideSpeed) * 0.55f) * TICK_DT;
        c->speed -= (12.0f + off * 18.0f) * TICK_DT;
        if (fabsf(c->sideSpeed) > 0.01f) {
            float oldSide = c->sideSpeed;
            c->sideSpeed -= copysignf((7.0f + off * 4.0f) * TICK_DT, c->sideSpeed);
            if (oldSide * c->sideSpeed < 0.0f)
                c->sideSpeed = 0.0f;
        }
        c->speed = fmaxf(0.0f, c->speed);
        G.cameraShake = fmaxf(G.cameraShake, 4.0f + off * 3.0f);
        if ((G.frameCount & 3) == 0)
            add_particle(G.W * 0.5f + (c->x > 0 ? 1 : -1) * 34.0f, G.H * 0.82f,
                         (frandf() - 0.5f) * 80.0f,
                         -90.0f - frandf() * 70.0f, 0.35f, 3.0f, 0xcab47c);
    }

    float ramp = ramp_height(c->distance);
    if (!c->airborne && ramp > 0.82f && c->speed > 82.0f &&
        fabsf(c->distance - G.lastRampZ) > 90.0f) {
        c->airborne = true;
        c->y = 0.08f;
        c->vy = 4.0f + c->speed * 0.018f + ramp * 1.4f;
        c->airTime = 0.0f;
        G.lastRampZ = c->distance;
        G.screenFlash = fmaxf(G.screenFlash, 0.18f);
    }

    if (c->airborne) {
        c->airTime += TICK_DT;
        c->vy -= 13.5f * TICK_DT;
        c->y += c->vy * TICK_DT;
        c->pitch += (boost ? -0.12f : 0.05f) * TICK_DT;
        c->roll += (c->steer * 0.55f + c->sideSpeed * 0.012f) * TICK_DT;
        if (c->y <= 0.0f && c->vy < 0.0f) {
            c->airborne = false;
            c->y = 0.0f;
            if (fabsf(c->x) > road_half_width(c->distance) + 6.5f) {
                trigger_crash("landing");
                return;
            }
            if (fabsf(c->x) > road_half_width(c->distance) + 1.0f)
                c->health -= 14.0f;
            G.bonusScore += 100 + (int)(c->airTime * 150.0f);
            G.combo += 2;
            G.cameraShake = fmaxf(G.cameraShake, 4.0f + fabsf(c->vy) * 0.55f);
            c->pitch *= 0.35f;
            c->roll *= 0.35f;
            c->sideSpeed *= 0.82f;
        }
    } else {
        float terrainPitch = atan2f(groundAhead - ground, 9.0f);
        c->pitch += (terrainPitch * 0.65f - c->pitch) * 0.12f;
        c->roll += (-c->steer * 0.22f - c->sideSpeed * 0.020f - c->roll) * 0.13f;
    }
    c->yaw += (c->steer * 0.28f + c->sideSpeed * 0.018f - c->yaw) * 0.12f;

    for (int i = 0; i < MAX_TRAFFIC; i++) {
        Traffic *t = &G.traffic[i];
        if (!t->active) continue;
        float rel = t->z - c->distance;
        if (rel < -1.5f || rel > 8.0f || c->airborne) continue;
        float hitW = t->w * 0.5f + 0.72f;
        if (fabsf(t->x - c->x) <= hitW) {
            float damage = t->type == TRAFFIC_TRUCK ? 42.0f :
                           (t->type == TRAFFIC_BARRIER ? 34.0f : 26.0f);
            c->health -= damage;
            c->speed *= t->type == TRAFFIC_TRUCK ? 0.42f : 0.56f;
            G.combo = 0;
            G.cameraShake = 18.0f;
            G.screenFlash = 0.55f;
            t->active = false;
            add_screen_burst(G.W * 0.5f + (t->x - c->x) * 26.0f, G.H * 0.74f,
                             36, t->color);
            pd_sound_play(PD_SOUND_TRAFFIC_IMPACT, 0.78f,
                          t->type == TRAFFIC_TRUCK ? 0.82f : 1.0f);
            if (c->health <= 0.0f) {
                trigger_crash("traffic");
                return;
            }
        }
    }

    if (c->health <= 0.0f || fabsf(c->x) > half + 6.5f) {
        trigger_crash(fabsf(c->x) > half + 6.5f ? "offroad" : "health");
        return;
    }

    if (c->speed > 130.0f) {
        int lines = (int)((c->speed - 120.0f) / 38.0f);
        for (int i = 0; i < lines; i++)
            if (frandf() < 0.42f) add_speed_line();
    }

    G.score = (int)c->distance + G.combo * 8 + G.bonusScore;
    if (G.score > G.bestScore) G.bestScore = G.score;
    spawn_until(760.0f);
    update_traffic();
}

void game_tick(void)
{
    G.frameCount++;

    if (G.state == GS_PLAYING) {
        update_driving();
    } else if (G.state == GS_CRASHED) {
        G.crashTimer += TICK_DT;
        if (G.crashTimer > 1.45f)
            G.state = GS_GAMEOVER;
    } else if (G.state == GS_TITLE) {
        G.car.distance += 22.0f * TICK_DT;
    }

    update_particles();
    G.cameraShake *= 0.90f;
    if (G.cameraShake < 0.05f) G.cameraShake = 0.0f;
    G.screenFlash *= 0.88f;
    if (G.screenFlash < 0.01f) G.screenFlash = 0.0f;
    pd_sound_update();
}

static void hold_for_key(int key)
{
    const float hold = 0.090f;
    if (key == KEY_UP || key == 'w' || key == 'W') G.holdAccel = hold;
    if (key == KEY_DOWN || key == 's' || key == 'S') G.holdBrake = hold;
    if (key == KEY_LEFT || key == 'a' || key == 'A') G.holdLeft = hold;
    if (key == KEY_RIGHT || key == 'd' || key == 'D') G.holdRight = hold;
    if (key == ' ') G.holdBoost = hold;
}

void game_set_held_controls(bool available, bool accel, bool brake,
                            bool left, bool right, bool boost)
{
    G.heldControls = available;
    G.heldAccel = available && accel;
    G.heldBrake = available && brake;
    G.heldLeft = available && left;
    G.heldRight = available && right;
    G.heldBoost = available && boost;
    if (available)
        G.holdAccel = G.holdBrake = G.holdLeft = G.holdRight =
            G.holdBoost = 0.0f;
}

void game_handle_key(int key)
{
    if (key == 'q' || key == 'Q') {
        G.quit = true;
        return;
    }

    switch (G.state) {
    case GS_TITLE:
        if (key == KEY_ENTER || key == ' ') game_start_run();
        break;
    case GS_PLAYING:
        if (key == KEY_ESC) {
            game_reset_to_title();
            return;
        }
        hold_for_key(key);
        break;
    case GS_CRASHED:
        break;
    case GS_GAMEOVER:
        if (key == KEY_ENTER || key == ' ') game_start_run();
        else if (key == KEY_ESC) game_reset_to_title();
        break;
    default:
        break;
    }
}

void game_autopilot_tick(void)
{
    if (G.state == GS_TITLE || G.state == GS_GAMEOVER) {
        game_start_run();
        return;
    }
    if (G.state != GS_PLAYING) return;

    float target = 0.0f;
    float nearest = 9999.0f;
    for (int i = 0; i < MAX_TRAFFIC; i++) {
        Traffic *t = &G.traffic[i];
        if (!t->active) continue;
        float rel = t->z - G.car.distance;
        if (rel < 24.0f || rel > 220.0f || rel > nearest) continue;
        if (fabsf(t->x - G.car.x) < 1.75f) {
            nearest = rel;
            target = t->x <= 0.0f ? 2.45f : -2.45f;
        }
    }
    if (fabsf(target) < 0.01f)
        target = -road_curve(G.car.distance + 65.0f) * 42.0f;
    target = clampf(target, -road_half_width(G.car.distance) + 1.0f,
                    road_half_width(G.car.distance) - 1.0f);

    if (G.car.x < target - 0.25f) G.holdRight = 0.11f;
    else if (G.car.x > target + 0.25f) G.holdLeft = 0.11f;

    if (G.car.speed < 158.0f) G.holdAccel = 0.11f;
    else if (G.car.speed > 188.0f) G.holdBrake = 0.10f;
    else G.holdAccel = 0.08f;

    if (G.car.boost > 70.0f && G.car.speed < 178.0f && nearest > 150.0f)
        G.holdBoost = 0.08f;
}
