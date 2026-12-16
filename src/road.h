#ifndef PD_ROAD_H
#define PD_ROAD_H
#include "pleb_driver.h"

#define RAMP_LENGTH 16.f
#define RAMP_HEIGHT .54f
#define RAMP_BACK 3.6f
#define RAMP_HALF 1.65f

typedef enum { BAY, CANYON, RIDGE, PORT } District;
extern const char *const district_names[DISTRICTS];

typedef struct {
    float x, y, slope, heading, bend, half;
} Road;

typedef struct {
    double z;
    int lane;
} Ramp;

uint32_t road_hash(uint32_t n);
void road_init(uint32_t seed);
Road road_at(double z);
District district_at(double z);
Ramp road_ramp(double from);
float ramp_lift(double z, float x);
bool on_bridge(double z);

#endif
