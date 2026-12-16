#include "pleb_driver.h"
#include "road.h"

#include <math.h>

/* Headless driver. Uses the same digital pedals and steering as a player,
 * with a short look ahead, and deliberately hunts accessible jumps. */
void game_autopilot(void)
{
    if (!running()) return;
    const Car *car = &G.car;
    float nearest = 120;
    for (int i = 0; i < MAX_TRAFFIC; ++i) {
        const Traffic *t = &G.traffic[i];
        if (t->active && !t->hit && !t->passed && t->z > -6)
            nearest = fminf(nearest, t->z);
    }
    Ramp ramp = road_ramp(G.distance);
    bool seek = ramp.z < G.distance + 95;
    float best = 1e6f, target = 0;
    for (int lane = -1; lane <= 1; ++lane) {
        float x = lane * road_at(G.distance).half * (2.f / 3);
        float cost = fabsf(car->x - x) * .45f + fabsf(x) * .08f;
        if (seek && lane == ramp.lane) cost -= 6;
        for (int i = 0; i < MAX_TRAFFIC; ++i) {
            const Traffic *t = &G.traffic[i];
            if (!t->active || t->hit || t->passed || t->lane != lane || t->z < -6) continue;
            if (t->z < 85 && t->z < nearest + 8) cost += 50;
            else if (t->z < 140) cost += 1.1f;
        }
        if (cost < best) {
            best = cost;
            target = x;
        }
    }
    float slide = car->sideSpeed * .060f + car->steer * .46f;
    float pull = corner_pull(G.distance + car->speed * .14f, car->speed);
    float error = target - car->x - slide + pull * .13f;
    G.held = (Controls){
        .accel = true, .left = error < -.12f, .right = error > .12f,
        .boost = (car->boosting || car->boost >= 42) && fabsf(pull) < 3.5f
    };
}
