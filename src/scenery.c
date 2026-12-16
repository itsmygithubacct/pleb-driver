#include "draw.h"

/* All placements and silhouettes are functions of the roadside station.
 * Looking away, changing detail or rendering an extra frame cannot move
 * anything or advance the traffic RNG. */
static void palm(Point base, float h, unsigned seed)
{
    if (!visible(base, h*.62f, h*1.26f)) return;
    float lean = ((int)(seed%23)-11)*.013f;
    Color wood = fog(V.pal.trunk,base.z);
    Color green = fog(V.pal.leaf,base.z);
    Color light = mix(green,V.pal.grass,.57f);
    Point p = base;
    for (int j = 1; j <= 6; ++j) {
        float t = j / 6.f;
        Point q = offset(base, lean*h*t*t, h*t, 0);
        float a = h*(.032f-.015f*t);
        beam(p,q,a,tint(wood,j & 1 ? .92f : 1.f));
        if (base.z < 90) {
            beam(offset(p,a*.54f,0,-.01f),offset(q,a*.54f,0,-.01f),a*.36f,tint(wood,1.25f));
            panel3(offset(q,0,-a*.64f,-.03f),a*2.3f,a*.72f,tint(wood,.82f));
        }
        p = q;
    }
    for (int i = 0; i < 11; ++i) {
        float s = i & 1 ? -1 : 1;
        unsigned r = road_hash(seed+(unsigned)i);
        float length = s * h * (.52f - (i%6)*.065f + (r%8)*.011f);
        float droop = ((int)((r>>5)%28)-17)*.017f;
        float rise = .13f + ((r>>10)%9) * .022f;
        Point start = offset(p,0,0,-i*.018f);
        Point mid = offset(start,length*.51f,h*(rise*.58f + droop*.51f),0);
        Point end = offset(start,length,h*droop,0);
        Point inner = offset(mid,length*.08f,-.094f*h,-.003f);
        Color shade = i%3 ? green : tint(green,.77f);
        Point shoulder = offset(start, length*.21f, h*(rise*.42f + droop*.18f),0);
        triangle(start,shoulder,inner,shade);
        triangle(shoulder,mid,inner,shade);
        triangle(inner,mid,end,shade);
        triangle(shoulder,mid,offset(mid,-.05f*length,h*.025f,0),light);
        triangle(start,shoulder,offset(shoulder,0,h*.016f,0),light);
        if (base.z < 125) {
            for (int f = 0; f < 4; ++f) {
                float t = .12f + f*.17f;
                Point q = offset(mid,(end.x-mid.x)*t,(end.y-mid.y)*t,-.005f);
                triangle(q,offset(q,length*.185f,-.027f*h,0),
                         offset(q,length*.12f,-h*(.135f-.021f*f),0),shade);
            }
        }
    }
}

static void pine(Point p, float height, unsigned r)
{
    if (!visible(p,height*.29f,height)) return;
    float h = height;
    Color green = fog(tint(V.pal.leaf,.8f + (r%13)*.026f),p.z);
    Color bright = mix(green,V.pal.grass,.36f);
    panel3(p,h*.058f,h*.67f,fog(V.pal.trunk,p.z));
    for (int i = 0; i < 4; ++i) {
        float w = h * (.225f - .042f*i);
        Point v = offset(p,0,h*(.15f + .17f*i),-.02f*i);
        Point top = offset(v,0,h*(.41f-.022f*i),0);
        Point split = offset(v,-.13f*w,.038f*h,-.01f);
        triangle(offset(v,-w,0,0),top,split,tint(green,.95f));
        triangle(split,top,offset(v,w,0,0),i & 1 ? bright : tint(bright,1.028f));
        if (p.z < 100 && i > 0) {
            Point tip = offset(v,w,-.003f*h,-.01f);
            triangle(tip,top,offset(top,w*.19f,-.17f*h,-.01f),mix(bright,V.pal.cloud,.36f));
        }
    }
}

static void brush(Point p, float h, unsigned seed)
{
    if (!visible(p,h*1.25f,h*1.3f)) return;
    Color c = fog(V.pal.leaf,p.z);
    for (int i = -3; i <= 3; ++i) {
        float dx = h * i * .35f;
        float dy = h * (.75f - i*i*.041f + ((seed >> (i+3))%8)*.057f);
        triangle(offset(p,-.28f*h,0,0),offset(p,dx,dy,0),
                 offset(p,.29f*h,0,0),i&1 ? c : mix(c,V.pal.grass,.29f));
    }
}

static void cactus(Point p, float h, unsigned seed)
{
    if (!visible(p,h*.55f,h)) return;
    Color c = fog(tint(V.pal.leaf,.72f),p.z);
    Color lit = tint(c,1.18f);
    panel3(p,.14f*h,h,c);
    panel3(offset(p,.043f*h,0,-.01f),.039f*h,h,lit);
    for (int s = -1; s <= 1; s += 2) {
        Point a = offset(p,s*h*.025f,h*(s < 0 ? .37f : .55f),0);
        Point b = offset(a,s*h*.23f,h*.052f,0);
        beam(a,b,h*.052f,c);
        panel3(offset(b,0,-.02f*h,0),.105f*h,h*(.2f+seed%16*.01f),c);
    }
}

/* Stepped sandstone with a lighter cap and exposed strata. */
static void mesa(Point p, float width, float h, unsigned seed)
{
    if (!visible(p,width*.93f,h)) return;
    static const float band[] = {0,.18f,.36f,.4f,.46f,.5f,.81f,.84f,.97f,1};
    static const float taper[] = {.94f,.73f,.54f,.52f,.46f,.38f,.34f,.34f,.31f,.32f};
    Color stone = fog(tint(V.pal.rock,.88f+(seed%8)*.022f),p.z);
    for (int i = 1; i < ARRAY_COUNT(band); ++i) {
        float w = width*taper[i-1], v = width*taper[i];
        float low = h*band[i-1], high = h*band[i];
        float cut = (seed%28)*.015f - .19f;
        Color c = (i == 3 || i == 7 || i == 9) ? mix(stone,V.pal.sand,.45f) : stone;
        Point a = offset(p, -w, low, 0), b = offset(p, -v, high, 0);
        Point m = offset(p, cut*w, low, -.28f*w), n = offset(p, cut*v, high, -.28f*v);
        quad(a,b,n,m,tint(c, i < 6 ? .85f : .75f));
        quad(m,n,offset(p,v,high,0),offset(p,w,low,0),tint(c,i < 6 ? 1.15f : 1.04f));
    }
}

static void sailboat(Point p, float h)
{
    if (!visible(p,h,h)) return;
    Color hull = fog(0x4c5269,p.z);
    Color sail = fog(0xfff2da,p.z);
    panel3(p,h*.92f,h*.09f,hull);
    panel3(p,h*.017f,h,hull);
    triangle(offset(p,-h*.41f,.14f*h,0),offset(p,-.02f*h,.14f*h,0),
             offset(p,-.02f*h,h,0),sail);
    triangle(offset(p,.02f*h,.14f*h,0),offset(p,h*.32f,h*.23f,0),
             offset(p,.02f*h,h*.79f,0),fog(0xe77453,p.z));
    panel3(offset(p,0,-.04f,0),h*1.52f,.09f,sail);
}

static void lighthouse(Point p)
{
    if (!visible(p,7,21)) return;
    Color paint = fog(0xffedd9,p.z), red = fog(0xe45145,p.z), dark = fog(0x424153,p.z);
    block(p,12,2,8,fog(V.pal.rock,p.z));
    for (int j = 0; j < 4; ++j) {
        float w = 5.9f - j*.52f;
        block(offset(p,0,2+j*3.4f,0),w,3.4f,w,j&1 ? red : paint);
        panel3(offset(p,0,3+j*3.4f,-w*.5f-.02f),.62f,1.02f,dark);
    }
    block(offset(p,0,15.6f,0),5.2f,.67f,5.2f,dark);
    block(offset(p,0,16.27f,0),3.3f,2.44f,3.3f,0xffe289);
    block(offset(p,0,18.71f,0),4.35f,.45f,4.35f,dark);
    triangle(offset(p,-2.2f,19,0),offset(p,2.2f,19,0),offset(p,0,21,0),red);
}

static void tower(Point p, float w, float h, unsigned seed)
{
    if (!visible(p,w,h)) return;
    Color dark = fog(tint(V.pal.trunk,1+(seed%5)*.02f),p.z);
    Color tintLight = seed&1 ? 0xffc79b : 0x8dcfff;
    Color trim = fog(seed%3 ? 0x38e6ef : 0xfa6096,p.z);
    block(p,w,h,w*.86f,dark);
    Point front = offset(p,0,0,-w*.43f-.02f);
    if (p.z > 60 || w < 10) {
        for (int i = 1; i < 13; ++i)
            if ((seed >> i)&1)
                panel3(offset(front,0,h*i/14,0),w*.65f,.52f,mix(dark,tintLight,.64f));
    } else {
        for (int i = 1; i < (int)h/3; ++i) {
            unsigned row = road_hash(seed+(unsigned)i);
            for (int j = -3; j <= 3; ++j) {
                Color c = mix(dark,tintLight,.1f + ((row>>(j+3))%9)*.084f);
                panel3(offset(front,j*w*.12f,i*2.83f,0),w*.076f,1.48f,c);
            }
        }
    }
    panel3(offset(front,0,h-.51f,0),w,.34f,trim);
    if (seed%3 == 0) {
        block(offset(p,0,h,0),w*.61f,h*.1f,w*.51f,dark);
        panel3(offset(p,0,h*1.1f,0),.24f,4,dark);
        panel3(offset(p,0,h*1.1f+4,0),.49f,.49f,0xff536e);
    }
    if (seed&2) panel3(offset(front,.435f*w,0,0),.3f,h,trim);
}

static void lamp(Point p, int side, float h)
{
    if (!visible(p,3,h+1)) return;
    Color c = fog(0x292844,p.z);
    Point top = offset(p,-side*.24f,h,0);
    Point tip = offset(top,-side*2.36f,.39f,0);
    beam(p,top,.094f,c);
    beam(top,tip,.085f,c);
    panel3(offset(tip,0,-.1f,0),1.06f,.24f,0xffbd78);
    panel3(offset(tip,0,-.034f,-.01f),.8f,.16f,0xfff8dc);
    lamp_glow(tip,1.53f,0xff9e4c,.22f);
    lamp_glow(tip,.66f,0xffdf85,.32f);
}

static void bridge_pier(Slice g)
{
    Color metal = fog(district_at(g.z)==PORT ? 0x994f88 : 0xd65242,g.p.z);
    Color light = fog(district_at(g.z)==PORT ? 0x4ef9ff : 0xffe2a4,g.p.z);
    float h = 24, w = g.half+2.55f;
    for (int s = -1; s <= 1; s += 2) {
        Point p = at(g,s*w,-1.7f);
        block(p,1.48f,h+2,1.74f,metal);
        panel3(offset(p,-s*.57f,1.55f,-.88f),.12f,h,light);
        panel3(offset(p,0,h+2,0),.46f,.49f,0xff384a);
        for (int j = -4; j <= 4; ++j) {
            if (!j) continue;
            Slice base = sample_road(g.z + 12*j);
            Point a = at(g,s*w,23.6f-fabsf((float)j)*1.5f);
            Point b = at(base,s*(base.half+2.12f),.82f);
            Color cable = fog(tint(metal,1.38f),g.p.z);
            quad(offset(a,-.068f,0,0),offset(a,.068f,0,0),
                 offset(b,.068f,0,0),offset(b,-.068f,0,0),cable);
        }
    }
    block(at(g,0,h-3),2*w,1.32f,1.73f,metal);
    block(at(g,0,h-7),2*w,.68f,1.73f,metal);
    for (int j = -3; j < 3; ++j)
        beam(at(g,j*w/3, j&1 ? h-6.5f : h-3),at(g,(j+1)*w/3, j&1 ? h-3 : h-6.5f),.18f,metal);
}

static void chevron(Point p, int s)
{
    if (!visible(p,1,2.45f)) return;
    Color ink = fog(0x231f33,p.z);
    panel3(p,.12f,1.9f,ink);
    p.y += 1.04f;
    panel3(p,1.47f,1.38f,ink);
    panel3(offset(p,0,.06f,-.01f),1.35f,1.26f,fog(0xffcc37,p.z));
    for (int i = -1; i <= 1; i+=2) {
        Point edge = offset(p,-s*.44f,.69f+i*.58f,-.03f);
        Point apex = offset(p,s*.11f,.69f,-.03f);
        quad(edge,offset(edge,s*.4f,0,0),offset(apex,s*.4f,0,0),apex,ink);
    }
}

void scenery(Slice g, int i)
{
    int local = i % (LEG_METERS/3);
    District d = district_at(g.z);
    bool bridge = on_bridge(g.z);
    if (bridge && ((d == PORT && local%52 == 39) || (d == BAY && local == 312)))
        bridge_pier(g);
    if (d == BAY && (local == 87 || local == 429))
        lighthouse(at(g,-42,-1.9f));
    if (d == BAY && !bridge && i%37 == 14)
        sailboat(at(g,-27.f-(i%51),-1.1f),6.f+i%5);
    for (int side = -1; side <= 1; side += 2) {
        unsigned r = road_hash((unsigned)i * 2 + (side+1)/2);
        if (g.bend*side < -.00365f && i%5 == 0)
            chevron(at(g,side*(g.half+1.81f),0),-side);
        else if (i%6 == 0 && g.p.z < 150 && !bridge) {
            Point p = at(g,side*(g.half+1.48f),0);
            panel3(p,.16f,.86f,fog(0xfff6dc,g.p.z));
            panel3(offset(p,0,.61f,-.012f),.17f,.18f,0x373349);
            panel3(offset(p,0,.66f,-.021f),.12f,.08f,0xff742d);
        }
        if (d == PORT && i%9 == 0)
            lamp(at(g,side*(g.half+2.24f),0),side,7.45f);
        if (bridge || (d == BAY && side < 0)) continue;
        Point near = at(g,side*(g.half+3.6f+(r%49)*.1f),-.29f);
        Point far = at(g,side*(g.half+10.f+(r>>4)%16),-1.f);
        if (i%3 == 0 && g.p.z < 72)
            brush(at(g,side*(g.half+2.7f+(r%31)*.1f),-.066f),.48f+(r%5)*.12f,r);
        switch (d) {
        case BAY:
            if (i%7 == 0 || (i%7==2 && r%4==0)) palm(near,6+(r%46)*.1f,r);
            if (i%5 == 2) palm(far,6.7f+(r%63)*.1f,r);
            if (i%36 == 7)
                palm(at(g,side*(23.f+r%5),.5f),14+(r%7),r);
            break;
        case CANYON:
            if (i%6 == 0) cactus(near,2.1f+(r%24)*.1f,r);
            if (i%9 == 0) mesa(far,12,7+(r%11),r);
            if (i%17 == 4) mesa(at(g,side*(48.f+r%24),-4),37+r%24,24+r%31,r);
            break;
        case RIDGE:
            if (i%3 == 0) pine(near,4.5f + (r%57)*.1f,r);
            if (i%2 == 0) pine(far,10 + ((r>>10)%12),r);
            if (i%4 == 3) pine(at(g,side*(32.f+r%15),2),16+r%16,r);
            break;
        case PORT:
            if (i%12 == 3) palm(near,6.4f+(r%42)*.1f,r);
            if (i%7 == 2) tower(far,10.f+(r%6),15+(r>>8)%34,r);
            if (i%15 == 5) tower(at(g,side*(58.f+r%29),-3),22+r%20,40+(r>>6)%63,r);
            break;
        }
    }
}
