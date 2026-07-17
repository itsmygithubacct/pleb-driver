#ifndef TERRAIN3D_H
#define TERRAIN3D_H

#include <stdbool.h>
#include <stdint.h>

#define TERRAIN3D_SIZE 400

void terrain3d_generate(uint32_t seed);
float terrain3d_height(float x, float z);
uint32_t terrain3d_color(float x, float z);
float terrain3d_road_center(float z);
float terrain3d_road_half_width(void);
float terrain3d_road_height(float z);
bool terrain3d_on_road(float x, float z, float tolerance);

#endif
