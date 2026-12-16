#include "draw.h"

/* Road coordinates are relative to a moving tangent plane. Shearing the
 * centreline instead of yawing each segment keeps the full road width at
 * every depth, even at the apex of a bend. */
Slice sample_road(double z)
{
    Road r = road_at(z);
    float d = (float)(z - V.distance);
    Point p = xyz(r.x - V.origin.x - V.heading * d - V.lateral,
                  r.y - V.origin.y - V.grade * d, d + V.back);
    return (Slice){p, r.half, r.slope - V.grade, r.heading - V.heading, r.bend, z};
}

bool visible(Point p, float radius, float height)
{
    return p.z > .7f && p.z < 355 &&
        (p.x + radius) * V.focal > -V.cx * p.z &&
        (p.x - radius) * V.focal < (V.w - V.cx) * p.z &&
        (V.eye - p.y - height) * V.focal < (V.h - V.cy) * p.z &&
        (V.eye - p.y) * V.focal > -V.cy * p.z;
}

typedef struct { float x, y, depth; } Vertex;

static inline Vertex screen(Point p)
{
    Pixel q = project(p);
    return (Vertex){q.x, q.y, 1 / p.z};
}

static inline void span(int row, float left, float right, float depth, float dx, Color col)
{
    int start = (int)ceilf(left - .5f);
    int end = (int)ceilf(right - .5f);
    if (start < 0) start = 0;
    if (end > V.w) end = V.w;
    if (start >= end) return;
    size_t index = (size_t)row * V.w;
    float *z = V.depth + index;
    uint32_t *pixels = V.canvas.px + index;
    depth += (start + .5f - left) * dx;
    for (int x = start; x < end; ++x) {
        if (depth >= z[x]) {
            z[x] = depth;
            pixels[x] = col;
        }
        depth += dx;
    }
}

static void half_triangle(Vertex a, Vertex b, Vertex lo, Vertex hi,
                          float dx, bool shortLeft, Color col)
{
    int y0 = (int)ceilf(lo.y - .5f);
    int y1 = (int)ceilf(hi.y - .5f);
    if (y0 < 0) y0 = 0;
    if (y1 > V.h) y1 = V.h;
    if (y0 >= y1 || hi.y == lo.y) return;
    float step1 = (b.x - a.x) / (b.y - a.y);
    float step2 = (hi.x - lo.x) / (hi.y - lo.y);
    float l = a.x + (y0 + .5f - a.y) * step1;
    float r = lo.x + (y0 + .5f - lo.y) * step2;
    float dz;
    if (shortLeft) {
        float tmp = step1; step1 = step2; step2 = tmp;
        tmp = l; l = r; r = tmp;
        dz = (hi.depth - lo.depth) / (hi.y - lo.y);
        a = lo;
    } else dz = (b.depth - a.depth) / (b.y - a.y);
    float d = a.depth + (y0 + .5f - a.y) * dz;
    for (int y = y0; y < y1; ++y) {
        span(y, l, r, d, dx, col);
        d += dz;
        l += step1;
        r += step2;
    }
}

/* Reciprocal depth is linear in screen space. Sampling pixel centres with
 * a half-open fill rule keeps neighbouring lane strips watertight. */
static inline void raster(Vertex a, Vertex b, Vertex c, Color col)
{
    if ((a.x < 0 && b.x < 0 && c.x < 0) ||
        (a.x >= V.w && b.x >= V.w && c.x >= V.w)) return;
    if (a.y > b.y) { Vertex t = a; a = b; b = t; }
    if (a.y > c.y) { Vertex t = a; a = c; c = t; }
    if (b.y > c.y) { Vertex t = b; b = c; c = t; }
    if (c.y <= 0 || a.y >= V.h || c.y - a.y < .0001f) return;
    float t = (b.y - a.y) / (c.y - a.y);
    float base = b.x - (a.x + t * (c.x - a.x));
    if (fabsf(base) < .0001f) return;
    float dx = (b.depth - (a.depth + (c.depth - a.depth) * t)) / base;
    col |= 0xff000000;
    half_triangle(a, c, a, b, dx, base < 0, col);
    half_triangle(a, c, b, c, dx, base < 0, col);
}

#define NEAR_PLANE 0.65f

static void clip_near(const Point *p, int count, Color col)
{
    Vertex polygon[8];
    int n = 0;
    Point a = p[count - 1];
    for (int i = 0; i < count; ++i) {
        Point b = p[i];
        if ((a.z < NEAR_PLANE) != (b.z < NEAR_PLANE)) {
            float t = (NEAR_PLANE - a.z) / (b.z - a.z);
            polygon[n++] = screen(xyz(a.x + (b.x - a.x) * t,
                                     a.y + (b.y - a.y) * t, NEAR_PLANE));
        }
        if (b.z >= NEAR_PLANE) polygon[n++] = screen(b);
        a = b;
    }
    for (int i = 2; i < n; ++i) raster(polygon[0], polygon[i-1], polygon[i], col);
}

void triangle(Point a, Point b, Point c, Color col)
{
    if (a.z < NEAR_PLANE || b.z < NEAR_PLANE || c.z < NEAR_PLANE) {
        Point p[] = {a, b, c};
        clip_near(p, 3, col);
    } else raster(screen(a), screen(b), screen(c), col);
}

void quad(Point a, Point b, Point c, Point d, Color col)
{
    if (a.z < NEAR_PLANE || b.z < NEAR_PLANE || c.z < NEAR_PLANE || d.z < NEAR_PLANE) {
        Point p[] = {a, b, c, d};
        clip_near(p, 4, col);
    } else {
        Vertex v0 = screen(a), v1 = screen(b), v2 = screen(c), v3 = screen(d);
        raster(v0, v1, v2, col);
        raster(v0, v2, v3, col);
    }
}

/* Billboard rooted at its bottom centre, for lights, signs and foliage. */
void panel3(Point p, float w, float h, Color c)
{
    if (p.z < NEAR_PLANE) return;
    Pixel q = project(p);
    float hw = w * q.scale * .5f;
    int lo = (int)ceilf(q.y - h * q.scale - .5f);
    int hi = (int)ceilf(q.y - .5f);
    if (lo < 0) lo = 0;
    if (hi > V.h) hi = V.h;
    for (int y = lo; y < hi; ++y)
        span(y, q.x - hw, q.x + hw, 1 / p.z, 0, c | 0xff000000);
}

/* Small pools of light, clipped against nearer geometry. They add light
 * to the surface without changing its depth. */
void lamp_glow(Point p, float radius, Color light, float strength)
{
    if (V.night <= 0 || p.z < 2 || p.z > 120) return;
    Pixel q = project(p);
    float r = q.scale * radius;
    int left = (int)fmaxf(q.x-r,0), right = (int)fminf(q.x+r+1,V.w);
    int top = (int)fmaxf(q.y-r,0), bottom = (int)fminf(q.y+r+1,V.h);
    if (right <= left || bottom <= top) return;
    float gain = strength*V.night*clampf((120-p.z)/70,0,1);
    float inv = 1/(r*r), z = 1/(p.z-.18f);
    for (int y=top; y<bottom; ++y) {
        float dy = y+.5f-q.y;
        for (int x=left; x<right; ++x) {
            size_t i = (size_t)y*V.w+x;
            float dx = x+.5f-q.x;
            float k = 1-(dx*dx+dy*dy)*inv;
            if (k <= 0 || V.depth[i] > z) continue;
            V.canvas.px[i] = 0xff000000 | mix(V.canvas.px[i],light,k*k*gain);
        }
    }
}

void beam(Point a, Point b, float radius, Color col)
{
    float x = b.x - a.x, y = b.y - a.y;
    float len = sqrtf(x*x + y*y);
    if (len < .001f) return;
    float dx = -y * radius / len, dy = x * radius / len;
    quad(offset(a, dx, dy, 0), offset(b, dx, dy, 0),
         offset(b, -dx, -dy, 0), offset(a, -dx, -dy, 0), col);
}

void block(Point p, float width, float height, float length, Color color)
{
    float x = width * .5f, z = length * .5f;
    Point a = offset(p, -x, 0, -z), b = offset(p, x, 0, -z);
    Point c = offset(p, x, 0, z), d = offset(p, -x, 0, z);
    Point aa = offset(a, 0, height, 0), bb = offset(b, 0, height, 0);
    Point cc = offset(c, 0, height, 0), dd = offset(d, 0, height, 0);
    quad(a, b, bb, aa, color);
    if (p.x > 0) quad(a, d, dd, aa, tint(color, .74f));
    else quad(b, c, cc, bb, tint(color, 1.14f));
    if (aa.y < V.eye) quad(aa, bb, cc, dd, tint(color, 1.27f));
    if (a.y > V.eye) quad(a, b, c, d, tint(color, .65f));
}
