#include "draw.h"

/* The sky, bounce light and road share one palette. Interpolate the light
 * over the last few seconds of each leg, before the next landmark. */
static const Palette light[DISTRICTS] = {
    [BAY] = {
        0x2778b5, 0x82d0de, 0xffdba5, 0x9acacc, 0x4c7f9b, 0x588b71, 0x9aca67,
        0xb98166, 0xeec88d, 0x515266, 0xf9edce, 0xe85a48, 0x28a7b6, 0xfff4c1,
        0xfff2dc, 0x177262, 0x653f49, 0xffce7a
    },
    [CANYON] = {
        0x645296, 0xf68074, 0xffd178, 0xef9777, 0xb85456, 0xb75b46, 0xe59053,
        0xbc5142, 0xf6ac68, 0x524355, 0xffe9b5, 0xe34736, 0xdc7268, 0xffeb97,
        0xffb87d, 0x596f58, 0x66343c, 0xffd679
    },
    [RIDGE] = {
        0x35356f, 0x8a79ca, 0xffb4a5, 0xada0d2, 0x535685, 0x384a68, 0x537f80,
        0x665876, 0xad8387, 0x39394e, 0xdad5df, 0xe64d54, 0x7378a4, 0xffdaa6,
        0xe5b0ce, 0x163f54, 0x292841, 0xffc46f
    },
    [PORT] = {
        0x0c1234, 0x263476, 0xc86caa, 0x515292, 0x2b316a, 0x1e2c52, 0x294569,
        0x2e2b54, 0x523b70, 0x262840, 0xbbdfef, 0xef4777, 0x283873, 0xf9eaff,
        0x625495, 0x192747, 0x181d38, 0xffc56e
    }
};

static void set_light(void)
{
    District now = district_at(V.distance);
    int next = (now + 1) % DISTRICTS;
    float t = clampf(((float)fmod(V.distance, LEG_METERS) - LEG_METERS + 230) / 280.f, 0, 1);
    if (G.mode == TOUR && V.distance >= TOUR_METERS - 230) {
        now = PORT;
        t = 0;
    } else if (V.distance >= LEG_METERS && fmod(V.distance, LEG_METERS) < 50) {
        next = now;
        now = (District)((now + DISTRICTS - 1) % DISTRICTS);
        t = (230.f + (float)fmod(V.distance, LEG_METERS)) / 280.f;
    }
    if (V.showroom) {
        now = BAY;
        next = CANYON;
        t = .39f;
    }
    t = t*t*(3 - 2*t);
    const Palette *a = &light[now], *b = &light[next];
#define BLEND(key) V.pal.key = mix(a->key, b->key, t)
    BLEND(sky); BLEND(mid); BLEND(horizon); BLEND(haze); BLEND(ridge);
    BLEND(land); BLEND(grass); BLEND(rock); BLEND(sand); BLEND(road);
    BLEND(edge); BLEND(curb); BLEND(water); BLEND(sun); BLEND(cloud);
    BLEND(leaf); BLEND(trunk); BLEND(window);
#undef BLEND
    V.night = (now == PORT ? 1 - t : 0) + (next == PORT ? t : 0);
    V.snow = (now == RIDGE ? 1 - t : 0) + (next == RIDGE ? t : 0);
    V.sunX = V.showroom ? .744f * V.w : (.68f - V.heading * .44f) * V.w;
    V.sunY = V.cy - V.h * (V.showroom ? .157f : .117f + V.night * .045f);
}

static float sun_radius(void)
{
    return V.h * (V.showroom ? .124f : .058f - V.night * .023f);
}

/* Composite the halo once per scanline while the gradient is still flat.
 * This avoids five full translucent ellipses over the same pixels. */
static void glow(Color *row, int y, Color base)
{
    float r = sun_radius(), dy = y+.5f-V.sunY;
    if (fabsf(dy) > r*2.8f) return;
    for (int i=8; i>=1; --i) {
        float s = r*(1+i*.225f);
        if (s <= fabsf(dy)) break;
        float half = sqrtf(s*s-dy*dy);
        int l = (int)roundf(V.sunX-half), h = (int)roundf(V.sunX+half);
        if (l < 0) l = 0;
        if (h > V.w) h = V.w;
        base = mix(base,V.pal.sun,.015f + .0036f*(8-i));
        for (int x=l; x<h; ++x) row[x] = base | 0xff000000;
    }
}

static void disc(void)
{
    float x = V.sunX, y = V.sunY, r = sun_radius();
    for (int i = -(int)r; i <= (int)r; ++i) {
        float hw = sqrtf(fmaxf(0, r*r - i*i));
        float f = i/r;
        Color c = mix(V.pal.sun, V.pal.horizon, (f + .5f) * .4f * (1 - V.night));
        if (V.showroom && f > .12f && fmodf(i, r * .16f) < f * r * .057f) continue;
        rect(x - hw, floorf(y) + i, 2 * hw, 1, c, 1);
    }
}

/* Long layered bands, broken at the ends into smaller sunlit wisps. */
static void clouds(void)
{
    float w = V.w, h = V.h;
    for (int i = 0; i < 32; ++i) {
        unsigned r = road_hash(i + 492u);
        float x = fmodf((r % 1103) * .00137f + 2.95f - V.heading * .39f +
                        (float)fmod(V.distance * .000027, 1.4) + (V.showroom ? V.time * .002f : 0), 1.4f);
        x = (x - .2f) * w;
        float y = V.cy - h * (.036f + ((r >> 12) % 245) * .001f);
        float size = h * (.04f + (r >> 21) % 182 * .001f);
        float depth = h * (.005f + (r % 11) * .001f);
        Color c = mix(V.pal.cloud, V.pal.horizon, (r % 5) * .11f);
        poly(x-size, y, x+size, y-depth*.5f, x+size*.53f, y+depth*.4f,
             x-size*.72f, y+depth*.5f, c, .49f);
        if (i % 3) {
            poly(x-size*.7f, y, x-size*.31f, y-depth*1.24f, x+size*.24f, y-depth,
                 x+size*.62f, y, c, .48f);
            rect(x - size*.38f, y + depth, size * .93f, h * .0025f, c, .6f);
        }
    }
}

static void skyline(float base)
{
    for (int i = 0; i < 92; ++i) {
        unsigned r = road_hash(i + 117u);
        float x = (fmodf(i * .017f + 1.5f - V.heading * .54f, 1.54f) - .24f) * V.w;
        float w = V.h * (.014f + (r % 24) * .001f);
        float h = V.h * (.045f + (r >> 10) % 103 * .001f);
        if (r % 9 == 0) h *= 1.55f;
        Color c = mix(V.pal.ridge, V.pal.haze, .08f + (r % 23) * .023f);
        if (x + w < 0 || x > V.w) continue;
        rect(x, base - h, w, h, c, 1);
        rect(x, base - h, w * .28f, h, tint(c, .82f), 1);
        if (r % 4 == 0) {
            rect(x + w * .2f, base - h * 1.09f, w*.6f, h*.1f, c, 1);
            rect(x + w * .43f, base - h * 1.24f, 1, h * .2f, c, 1);
            rect(x + w * .43f, base - h * 1.24f, 2, 2, 0xff5555, 1);
        }
        Color window = r & 2 ? 0x87ddff : V.pal.window;
        for (int j = 0; j < 7; ++j) {
            if ((r >> j) & 1)
                rect(x + w*.39f, base-h + (j+.7f) * h/9, w*.46f, 1, window, .78f);
        }
        if (r % 7 == 0) rect(x, base-h, w, 2, 0xff78ce, .9f);
    }
}

static float noise(float x, unsigned salt)
{
    int i = (int)floorf(x);
    float f = x - i;
    float a = (float)(road_hash((unsigned)i ^ salt) & 1023);
    float b = (float)(road_hash((unsigned)(i+1) ^ salt) & 1023);
    return (a + (b-a)*f) / 1024;
}

static float crest(float t, int layer)
{
    return .55f * noise(t, layer + 11) + .27f * noise(t * 3.3f, layer + 21) +
           .14f * noise(t * 10, layer + 37) + .04f * noise(t * 31, layer + 49);
}

/* The nearest silhouette hides everything behind it. Work front to back
 * within each column, blending the mist over the visible face only. */
static void mountains(void)
{
    struct Ridge {
        float step, start, height;
        Color face, side, cap, edge;
    } layers[3];
    for (int i=0; i<3; ++i) {
        struct Ridge *r = &layers[i];
        r->step = (3.2f + i*.75f) / V.h;
        r->start = (float)fmod(V.distance*.00036*(i+1),1024) + V.heading*3;
        r->height = V.h * (.26f-.057f*i) * (1+.3f*V.snow);
        Color face = mix(V.pal.horizon,V.pal.ridge,.36f+.24f*i);
        r->side = mix(face,V.pal.ridge,.54f);
        r->face = mix(face,V.pal.haze,V.night*.36f);
        r->cap = mix(r->face,0xffede5,.77f*V.snow);
        r->edge = mix(r->side,0xffede5,.44f*V.snow);
    }
    float mist = V.cy-V.h*.04f;
    float depth = V.h*.085f;
    for (int x=0; x<V.w; ++x) {
        int bottom = (int)ceilf(mist+depth);
        for (int i=2; i>=0; --i) {
            const struct Ridge *r = &layers[i];
            float t = r->start + r->step*x;
            float peak = crest(t,i);
            int top = (int)(V.cy + V.h*(.008f+.012f*i) - r->height*peak);
            if (top < 0) top = 0;
            if (top >= bottom) continue;
            float facet = fmaxf(0,(peak-crest(t-.075f,i))*1.48f-.018f);
            int shade = top+(int)(r->height*facet);
            int snow = V.snow>0 && i<2 ?
                (int)(V.cy - r->height*(1-.47f*V.snow+.11f*noise(t*17,i))) : 0;
            for (int y=top; y<bottom; ++y) {
                Color c = y < shade ? (y < snow ? r->edge : r->side) :
                                      (y < snow ? r->cap : r->face);
                if (y > mist) c = mix(c,V.pal.haze,(y-mist)/depth);
                V.canvas.px[(size_t)y*V.w+x] = c | 0xff000000;
            }
            bottom = top;
        }
    }
}

void sky(void)
{
    set_light();
    for (int y = 0; y < V.h; ++y) {
        float t = y / V.cy;
        Color color = t < .55f ? mix(V.pal.sky, V.pal.mid, t / .55f) :
                      t < 1 ? mix(V.pal.mid, V.pal.horizon, (t-.55f)/.45f) : V.pal.haze;
        uint32_t *row = V.canvas.px + (size_t)y * V.w;
        for (int x = 0; x < V.w; ++x) row[x] = color | 0xff000000;
        glow(row,y,color);
    }
    if (V.night > 0) {
        for (unsigned j = 0; j < 95; ++j) {
            unsigned r = road_hash(j * 543u);
            float x = fmodf((r % 997) * .001f + 1.15f - V.heading*.24f, 1.06f);
            float y = (r >> 10) % 290 * .001f;
            rect(x * V.w, y * V.h, j%3 ? 1 : 2, 1, 0xffefd9, V.night);
        }
    }
    disc();
    clouds();
    mountains();
    if (V.night > 0) skyline(V.cy + V.h*(.056f + .37f*(1-V.night)));
}
