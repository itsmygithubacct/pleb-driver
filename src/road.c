#include "road.h"
#include <math.h>

const char *const district_names[DISTRICTS] = {
    "Palm Bay", "Copper Canyon", "Pine Ridge", "Midnight Port"
};

uint32_t road_hash(uint32_t n)
{
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}

/* All consumers use metres along the same centreline. The derivatives
 * drive camera alignment, bend signs and the lateral load on the tires.
 * Keep absolute distances in double so long runs don't lose sub-tick input. */
static double phase[5];
static uint32_t route;

void road_init(uint32_t seed)
{
    route = seed;
    for (int i = 0; i < ARRAY_COUNT(phase); ++i)
        phase[i] = (road_hash(seed + (uint32_t)i) >> 8) * (6.283185307 / 16777216.);
}

Road road_at(double z)
{
    const double a = z * .0063 + phase[0];
    const double b = z * .0137 + phase[1];
    const double c = z * .0242 + phase[2];
    const double u = z * .0104 + phase[3];
    const double v = z * .0197 + phase[4];
    const double sa = sin(a), sb = sin(b), sc = sin(c);
    return (Road){
        .x = (float)(29 * sa + 17 * sb + 5.4 * sc),
        .heading = (float)(29 * .0063 * cos(a) + 17 * .0137 * cos(b) + 5.4 * .0242 * cos(c)),
        .bend = (float)(-29 * .0063 * .0063 * sa - 17 * .0137 * .0137 * sb - 5.4 * .0242 * .0242 * sc),
        .y = (float)(6.8 * sin(u) + 1.85 * sin(v)),
        .slope = (float)(6.8 * .0104 * cos(u) + 1.85 * .0197 * cos(v)),
        .half = (float)(5.95 + .28 * sa + .16 * sb)
    };
}

District district_at(double z)
{
    return (District)((int)floor(fmax(z, 0.) / LEG_METERS) % DISTRICTS);
}

/* Optional launch strips end at a precise, reproducible lip, two per leg. */
Ramp road_ramp(double from)
{
    int leg = (int)floor(from / LEG_METERS);
    double local = from - leg * LEG_METERS;
    if (local > 1120.) {
        ++leg;
        local = 0.;
    }
    bool second = local > 460.;
    uint32_t id = (uint32_t)leg * 2u + second;
    int lane = id == 0 ? 0 : (int)(road_hash(route ^ id) % 3u) - 1;
    return (Ramp){leg * LEG_METERS + (second ? 1120. : 460.), lane};
}

float ramp_lift(double z, float x)
{
    /* Behind the lip, traffic and a slow player roll down a short apron. */
    Ramp r = road_ramp(z - RAMP_BACK);
    float d = (float)(r.z - z);
    if (d > RAMP_LENGTH || fabsf(x - r.lane * road_at(z).half * (2.f/3)) > RAMP_HALF)
        return 0;
    return RAMP_HEIGHT * (d < 0 ? 1 + d/RAMP_BACK : 1 - d/RAMP_LENGTH);
}

bool on_bridge(double z)
{
    double d = fmod(z, LEG_METERS);
    return (district_at(z) == PORT && d > 180 && d < 880) ||
           (district_at(z) == BAY && d > 830 && d < 1060);
}
