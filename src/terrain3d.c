#include "terrain3d.h"
#include <math.h>
#include <string.h>

static float heights[TERRAIN3D_SIZE][TERRAIN3D_SIZE];
static float smoothBuf[TERRAIN3D_SIZE][TERRAIN3D_SIZE];
static uint32_t rng_state = 1;
static bool generated = false;

static uint32_t rng_next(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x ? x : 1;
    return rng_state;
}

static float rngf(void)
{
    return (rng_next() >> 8) * (1.0f / 16777216.0f);
}

static int wrap_i(int v)
{
    int r = v % TERRAIN3D_SIZE;
    return r < 0 ? r + TERRAIN3D_SIZE : r;
}

static float clamp_local(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static uint32_t rgb3(int r, int g, int b)
{
    r = r < 0 ? 0 : (r > 255 ? 255 : r);
    g = g < 0 ? 0 : (g > 255 ? 255 : g);
    b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static int noisei(int x, int z)
{
    uint32_t n = (uint32_t)(x * 374761393u + z * 668265263u + 0x9e3779b9u);
    n = (n ^ (n >> 13)) * 1274126177u;
    return (int)((n ^ (n >> 16)) & 255);
}

static void smooth_heights_once(void)
{
    for (int z = 0; z < TERRAIN3D_SIZE; z++) {
        for (int x = 0; x < TERRAIN3D_SIZE; x++) {
            float centre = heights[z][x] * 4.0f;
            float sides =
                heights[z][wrap_i(x - 1)] + heights[z][wrap_i(x + 1)] +
                heights[wrap_i(z - 1)][x] + heights[wrap_i(z + 1)][x];
            float corners =
                heights[wrap_i(z - 1)][wrap_i(x - 1)] +
                heights[wrap_i(z - 1)][wrap_i(x + 1)] +
                heights[wrap_i(z + 1)][wrap_i(x - 1)] +
                heights[wrap_i(z + 1)][wrap_i(x + 1)];
            smoothBuf[z][x] = (centre + sides * 2.0f + corners * 0.75f) / 15.0f;
        }
    }
    memcpy(heights, smoothBuf, sizeof heights);
}

float terrain3d_road_center(float z)
{
    int gz = wrap_i((int)floorf(z));
    return sinf(gz * 0.05f) * 15.0f;
}

float terrain3d_road_half_width(void)
{
    return 10.0f;
}

void terrain3d_generate(uint32_t seed)
{
    rng_state = seed ? seed : 1;
    memset(heights, 0, sizeof heights);

    for (int hill = 0; hill < 34; hill++) {
        int cx = (int)(rngf() * (TERRAIN3D_SIZE - 1));
        int cz = (int)(rngf() * (TERRAIN3D_SIZE - 1));
        int radius = 15 + (int)(rngf() * 26.0f);
        float height = 4.0f + rngf() * 22.0f;

        for (int z = cz - radius; z <= cz + radius; z++) {
            if (z < 0 || z >= TERRAIN3D_SIZE) continue;
            for (int x = cx - radius; x <= cx + radius; x++) {
                if (x < 0 || x >= TERRAIN3D_SIZE) continue;
                float dx = (float)(x - cx);
                float dz = (float)(z - cz);
                float dist = sqrtf(dx * dx + dz * dz);
                if (dist >= radius) continue;
                float u = 1.0f - dist / radius;
                heights[z][x] += height * u * u;
            }
        }
    }

    smooth_heights_once();
    smooth_heights_once();

    float roadElevation = 0.0f;
    int half = TERRAIN3D_SIZE / 2;
    int roadWidth = (int)(terrain3d_road_half_width() * 2.0f);
    for (int z = 0; z < TERRAIN3D_SIZE; z++) {
        int roadCenter = half + (int)roundf(terrain3d_road_center((float)z));

        if (z % 80 < 50) roadElevation += rngf() * 0.20f - 0.10f;
        else if (z % 80 < 65) roadElevation += 0.30f;
        else roadElevation -= 0.20f;
        roadElevation = clamp_local(roadElevation, -5.0f, 30.0f);

        for (int x = roadCenter - roadWidth / 2 - 4; x <= roadCenter + roadWidth / 2 + 4; x++) {
            if (x < 0 || x >= TERRAIN3D_SIZE) continue;
            float dist = fabsf((float)(x - roadCenter));
            if (dist <= roadWidth * 0.5f) {
                heights[z][x] = roadElevation;
            } else {
                float blend = 1.0f - clamp_local((dist - roadWidth * 0.5f) / 4.0f, 0.0f, 1.0f);
                heights[z][x] = heights[z][x] * (1.0f - blend) + roadElevation * blend;
            }
        }
    }
    generated = true;
}

float terrain3d_height(float x, float z)
{
    if (!generated) terrain3d_generate(1);

    float gx = x + TERRAIN3D_SIZE * 0.5f;
    float gz = z;
    int x0 = wrap_i((int)floorf(gx));
    int z0 = wrap_i((int)floorf(gz));
    int x1 = wrap_i(x0 + 1);
    int z1 = wrap_i(z0 + 1);
    float tx = gx - floorf(gx);
    float tz = gz - floorf(gz);

    float a = heights[z0][x0] * (1.0f - tx) + heights[z0][x1] * tx;
    float b = heights[z1][x0] * (1.0f - tx) + heights[z1][x1] * tx;
    return a * (1.0f - tz) + b * tz;
}

float terrain3d_road_height(float z)
{
    return terrain3d_height(terrain3d_road_center(z), z);
}

bool terrain3d_on_road(float x, float z, float tolerance)
{
    return fabsf(x - terrain3d_road_center(z)) <= terrain3d_road_half_width() + tolerance;
}

uint32_t terrain3d_color(float x, float z)
{
    float h = terrain3d_height(x, z);
    float center = terrain3d_road_center(z);
    float dist = fabsf(x - center);
    float half = terrain3d_road_half_width();
    int gx = (int)floorf(x + TERRAIN3D_SIZE * 0.5f);
    int gz = (int)floorf(z);

    if (dist < half) {
        int n = (noisei(gx, gz) % 20) - 10;
        int base = 50 + n;
        if (fabsf(x - center) < 0.18f && (wrap_i(gz) % 8) < 4)
            return 0xf7d348;
        if ((fabsf(dist - half * 0.45f) < 0.10f) && (wrap_i(gz) % 12) < 6)
            return 0xdce6e8;
        return rgb3(base, base, base + 3);
    }

    if (dist < half + 2.2f)
        return rgb3(180, 174, 138);

    int textureVariation = ((int)floorf(x * 2.0f) + (int)floorf(z * 2.0f)) % 3;
    textureVariation *= 5;
    float hr = terrain3d_height(x + 1.0f, z);
    float hf = terrain3d_height(x, z + 1.0f);
    int slopeShade = (int)((fabsf(hr - h) + fabsf(hf - h)) * 9.0f);

    if (h < 2.0f)
        return rgb3(42 + textureVariation - slopeShade,
                    98 + textureVariation - slopeShade,
                    42 - slopeShade);
    if (h < 8.0f)
        return rgb3(60 + textureVariation - slopeShade,
                    138 + textureVariation - slopeShade,
                    60 - slopeShade);
    if (h < 15.0f)
        return rgb3(82 + textureVariation - slopeShade,
                    120 + textureVariation - slopeShade,
                    50 - slopeShade);
    if (h < 22.0f)
        return rgb3(120 + textureVariation - slopeShade,
                    102 + textureVariation - slopeShade,
                    62 - slopeShade);
    return rgb3(142 + textureVariation - slopeShade,
                142 + textureVariation - slopeShade,
                142 + textureVariation - slopeShade);
}
