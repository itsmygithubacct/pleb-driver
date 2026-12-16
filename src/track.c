#include "draw.h"

/* Three-metre sections are indexed in world space so markings never swim. */
static void strip(Slice a, Slice b, float left, float right, Color color)
{
    quad(at(a, a.half*left, 0), at(a, a.half*right, 0),
         at(b, b.half*right, 0), at(b, b.half*left, 0), color);
}

static void ribbon(Slice a, Slice b, int side, float left, float y, float right,
                   float height, Color color)
{
    quad(at(a, side*(a.half + left), y), at(a, side*(a.half + right), height),
         at(b, side*(b.half + right), height), at(b, side*(b.half + left), y), color);
}

static void asphalt(Slice a, Slice b, int i)
{
    float z = a.p.z;
    bool dark = i & 1;
    bool dash = (i % 4 + 4) % 4 == 0;
    bool contrast = opt(OPT_CONTRAST);
    Color road = fog(tint(V.pal.road, dark ? .978f : 1), z);
    Color lane = fog(contrast ? 0xffffff : mix(V.pal.edge, V.pal.road, .08f), z);
    Color gutter = mix(road, 0x11122a, .18f);
    if (z < 93) {
        Color tyre = mix(road, 0x16152b, .095f);
        Color gloss = mix(road, V.pal.mid, .05f);
        for (int l = -1; l <= 1; ++l) {
            float x = l * (2.f/3);
            float lo = x - .33333334f + (l > -1 ? .016f : .058f);
            float hi = x + .33333334f - (l < 1 ? .016f : .058f);
            strip(a, b, lo, x-.213f, road);
            strip(a, b, x-.213f, x-.096f, tyre);
            strip(a, b, x-.096f, x+.096f, gloss);
            strip(a, b, x+.096f, x+.213f, tyre);
            strip(a, b, x+.213f, hi, road);
        }
    } else {
        strip(a, b, -.942f, -.34933334f, road);
        strip(a, b, -.31733334f, .31733334f, road);
        strip(a, b, .34933334f, .942f, road);
    }
    for (int s = -1; s <= 1; s += 2) {
        float x = s / 3.f;
        strip(a, b, x-.016f, x+.016f, dash ? lane : road);
        strip(a, b, s*.942f, s*.978f, lane);
        strip(a, b, s*.978f, s, gutter);
        Color curb = fog((i & 2) ? V.pal.edge : V.pal.curb, z);
        ribbon(a,b,s,0,0,.43f,0,curb);
        ribbon(a,b,s,.43f,0,.51f,0,gutter);
        Color shoulder = mix(road, V.pal.sand, on_bridge(a.z) ? .15f : .48f);
        ribbon(a,b,s,.51f,0,1.78f,0,tint(shoulder, dark ? .966f : 1));
    }
}

static void rail(Slice a, Slice b, int side, int i, bool bridge)
{
    float z = a.p.z;
    Color steel = fog(mix(0x80909a, V.pal.ridge, .63f), z);
    Color top = fog(mix(V.pal.edge, V.pal.ridge, .21f), z);
    float height = bridge ? 1.f : .76f;
    if (bridge) {
        ribbon(a,b,side,1.79f,0,1.8f,.46f,tint(steel,.78f));
        ribbon(a,b,side,1.8f,.46f,2.2f,.46f,top);
        ribbon(a,b,side,1.82f,.6f,1.82f,.69f,steel);
    }
    ribbon(a,b,side,1.82f,height-.19f,1.82f,height,steel);
    ribbon(a,b,side,1.82f,height,2.04f,height,top);
    if (z < 115) {
        ribbon(a,b,side,1.81f,height-.22f,1.81f,height-.17f,tint(steel,.55f));
        if (bridge) ribbon(a,b,side,1.81f,height-.08f,1.81f,height-.04f,
                          V.night > .45f ? 0x6de6f6 : 0xffdd92);
    }
    if (i % 2 == 0 && z < 155) {
        Point p = at(a, side*(a.half+1.98f), 0);
        block(p, .16f, height, .14f, tint(steel,.70f));
        if (i % 6 == 0) panel3(offset(p, -side*.17f, height-.13f, 0), .13f, .11f, 0xffb54c);
    }
}

static float hill(Slice a, int side, float k)
{
    float d = (float)fmod(a.z * .01, 125.663706144);
    return k * (.65f + .25f * sinf(3.f*d+side) + .28f * sinf(1.05f*d-side*3.6f)
                + .064f * sinf(12.6f*d+side));
}

static void landscape(Slice a, Slice b, int i)
{
    float z = a.p.z;
    District d = district_at(a.z);
    bool bridge = on_bridge(a.z + 1.5);
    for (int s = -1; s <= 1; s += 2) {
        bool sea = bridge || (d == BAY && s == -1);
        if (sea || fabsf(a.bend) > .0047f || d == PORT || (i % 150 + 150) % 150 < 34)
            rail(a,b,s,i,bridge);
        Color verge = fog(V.pal.sand, z);
        float bank = bridge ? 1.96f : 3.7f;
        ribbon(a,b,s,1.78f,0,bank,0,tint(verge, i & 2 ? .96f : 1));
        if (sea) {
            float beach = bridge ? 2.f : 7.5f;
            Color water = fog(mix(V.pal.water, V.pal.sky, (i & 1) ? .11f : .03f), z);
            ribbon(a,b,s,bank,0,beach,-1.46f,tint(verge,.87f));
            ribbon(a,b,s,beach,-1.46f,beach+.8f,-1.46f,mix(water,V.pal.edge,.6f));
            ribbon(a,b,s,beach+.8f,-1.46f,1050,-1.46f,water);
            if (z > 2 && z < 185) {
                uint32_t r = road_hash((uint32_t)i);
                for (int j = 0; j < 4; ++j, r = road_hash(r)) {
                    float x = beach + 1 + (r % 1100) * .075f;
                    Point p = at(a, s*(a.half + x), -1.39f);
                    panel3(p, .8f + (r >> 15) % 6, .04f, mix(water, V.pal.sun, .49f));
                }
            }
            continue;
        }
        Color grass = fog(tint(V.pal.grass, i & 2 ? .96f : 1), z);
        ribbon(a,b,s,bank,0,12,-.2f,grass);
        Color far = fog(V.pal.land, z);
        float k = d == CANYON ? 5 : d == RIDGE ? 12 : d == BAY ? 3.8f : .8f;
        Point u = at(a, s*(a.half+34), hill(a,s,k));
        Point v = at(b, s*(b.half+34), hill(b,s,k));
        Point l = at(a, s*(a.half+12), -.2f), r = at(b, s*(b.half+12), -.2f);
        Color shade = mix(far, grass, clampf(.53f - (v.y-u.y)*.22f, .08f, .94f));
        triangle(l, r, u, shade);
        triangle(r, u, v, tint(shade, .948f));
        quad(u, v, at(b, s*1050, 0), at(a, s*1050, 0), far);
    }
}

static Point ramp_point(double z, int lane, float y)
{
    Slice s = sample_road(z);
    return at(s,lane*s.half*(2.f/3),y+.025f);
}

static Point ramp_mark(Point a, Point b, float t, float x)
{
    return xyz(a.x+(b.x-a.x)*t+x, a.y+(b.y-a.y)*t+.016f, a.z+(b.z-a.z)*t);
}

static void ramp(double z, int lane)
{
    /* Follow the bend and grade under each arrow. A single flat slab can
     * cut through the road at the crest of a hill. */
    Point a = ramp_point(z-RAMP_LENGTH,lane,0);
    Color gold = fog(0xffb014,a.z), edge = fog(0xfff3c5,a.z);
    Color black = fog(0x272042,a.z);
    for (int i=0; i<5; ++i) {
        float t = (i+1)*.25f;
        Point b = i==4 ? ramp_point(z+RAMP_BACK,lane,0) :
                         ramp_point(z-RAMP_LENGTH*(1-t),lane,RAMP_HEIGHT*t);
        float half = RAMP_HALF;
        quad(offset(a,-half,0,0),offset(a,half,0,0),offset(b,half,0,0),
             offset(b,-half,0,0),black);
        for (int s=-1; s<=1; s+=2) {
            Point left = offset(a,s*half,0,0), right = offset(b,s*half,0,0);
            quad(left,right,offset(right,0,-.59f,0),offset(left,0,-.59f,0),tint(gold,.73f));
            quad(offset(left,0,.012f,0),offset(right,0,.012f,0),
                 offset(right,-s*.2f,.012f,0),offset(left,-s*.2f,.012f,0),gold);
            if (i<4)
                quad(ramp_mark(a,b,.08f,s*1.26f),ramp_mark(a,b,.45f,0),
                     ramp_mark(a,b,.76f,0),ramp_mark(a,b,.39f,s*1.26f),i==3 ? edge : gold);
        }
        a = b;
    }
}

static void gate(double z)
{
    Slice g = sample_road(z);
    if (g.p.z < 1 || g.p.z > 324) return;
    bool finish = G.mode == TOUR && z == TOUR_METERS;
    Color ink = fog(0x182137,g.p.z);
    Color accent = fog(finish ? 0xffc536 : 0x56ffdd, g.p.z);
    float w = g.half + 1.28f;
    for (int s = -1; s <= 1; s += 2) {
        Point p = at(g, s*w, 0);
        block(p,.48f,6.6f,.8f,ink);
        for (int j = 0; j < 5; ++j)
            panel3(offset(p,0,.3f+j*.99f,-.412f),.27f,.62f,accent);
    }
    block(at(g,0,5.3f),2*w+.5f,1.34f,.78f,ink);
    panel3(at(g,0,5.32f),2*w,.09f,accent);
    for (int i = 0; i < 28; ++i) {
        float dx = (i+.5f)/14.f - 1;
        panel3(offset(at(g,dx*w,5.49f+(i%2)*.46f),0,0,-.4f),w/14,.46f,accent);
    }
    ribbon(sample_road(z-.42),g,1,-g.half*2,.016f,0,.016f,accent);
}

void draw_track(void)
{
    int first = (int)floor((V.distance-V.back) / 3);
    Slice a = sample_road(first * 3.);
    for (int i = first; i < first + 123; ++i) {
        Slice b = sample_road((i+1) * 3.);
        if (b.p.z > 1) {
            landscape(a,b,i);
            asphalt(a,b,i);
        }
        a = b;
    }
    Ramp r = road_ramp(V.distance-V.back-RAMP_BACK);
    if (r.z - V.distance < 260) ramp(r.z,r.lane);
    double gateZ = (floor((V.distance - V.back)/LEG_METERS)+1) * LEG_METERS;
    if (gateZ > 0) gate(gateZ);
    for (int i = first + 1; i < first + 114; ++i)
        scenery(sample_road(i * 3.),i);
}
