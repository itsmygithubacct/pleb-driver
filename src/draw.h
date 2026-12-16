#ifndef PD_DRAW_H
#define PD_DRAW_H

#include "road.h"
#include "soft_raster.h"
#include <math.h>

typedef uint32_t Color;
typedef struct { float x, y, z; } Point;
typedef struct { float x, y, scale; } Pixel;
typedef struct { Point p; float half, slope, angle, bend; double z; } Slice;

typedef struct {
    Color sky, mid, horizon, haze, ridge, land, grass, rock, sand;
    Color road, edge, curb, water, sun, cloud, leaf, trunk, window;
} Palette;

typedef struct {
    sr_canvas canvas;
    float *depth;
    uint8_t *rgba;
    int w, h;
    bool showroom;
    double distance;
    float focal, cx, cy, back, eye, lateral, grade, heading;
    float time, night, snow, sunX, sunY;
    Road origin;
    Palette pal;
} View;

extern View V;

static inline Point xyz(float x, float y, float z)
{
    return (Point){x, y, z};
}

static inline Point offset(Point p, float x, float y, float z)
{
    return xyz(p.x + x, p.y + y, p.z + z);
}

static inline Point at(Slice s, float x, float y)
{
    return offset(s.p, x, y, 0);
}

static inline Pixel project(Point p)
{
    float scale = V.focal / p.z;
    return (Pixel){V.cx + p.x * scale, V.cy + (V.eye - p.y) * scale, scale};
}

static inline Color mix(Color a, Color b, float t)
{
    if (t <= 0) return a;
    if (t >= 1) return b;
    unsigned k = (unsigned)(256 * t);
    unsigned rb = (a & 0xff00ff) * (256 - k) + (b & 0xff00ff) * k;
    unsigned g = (a & 0xff00) * (256 - k) + (b & 0xff00) * k;
    return ((rb >> 8) & 0xff00ff) | ((g >> 8) & 0xff00);
}

static inline Color tint(Color color, float scale)
{
    return scale < 1 ? mix(0, color, scale) : mix(color, 0xfff5db, scale - 1);
}

static inline Color fog(Color c, float z)
{
    float f = clampf((z - 22) / 330, 0, 1);
    return mix(c, V.pal.haze, f * (.55f + .45f * f));
}

static inline void rect(float x, float y, float w, float h, Color c, float opacity)
{
    sr_fill_rect(&V.canvas, x, y, w, h, c, opacity);
}

static inline void oval(float x, float y, float rx, float ry, Color c, float opacity)
{
    sr_fill_ellipse(&V.canvas, x, y, rx, ry, c, opacity);
}

static inline void line(float x1, float y1, float x2, float y2, float w, Color c, float opacity)
{
    sr_line(&V.canvas, x1, y1, x2, y2, w, c, opacity, 0, 0);
}

static inline void poly(float x0, float y0, float x1, float y1, float x2, float y2,
                        float x3, float y3, Color c, float alpha)
{
    float x[] = {x0, x1, x2, x3}, y[] = {y0, y1, y2, y3};
    sr_fill_polygon(&V.canvas, x, y, 4, c, alpha);
}

Slice sample_road(double z);
bool visible(Point p, float radius, float height);
void triangle(Point a, Point b, Point c, Color col);
void quad(Point a, Point b, Point c, Point d, Color col);
void panel3(Point p, float w, float h, Color col);
void lamp_glow(Point p, float radius, Color light, float strength);
void beam(Point a, Point b, float radius, Color col);
void block(Point p, float width, float height, float length, Color color);

void sky(void);
void scenery(Slice s, int index);
void draw_track(void);
void vehicles(void);
void interface(void);
void effects(void);

#endif
