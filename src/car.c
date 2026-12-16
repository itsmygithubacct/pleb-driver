#include "draw.h"

/* The same solid body is drawn on the road and in the garage. Rotate the
 * basis once, then place the body panels, glass, wheels and lamps in it. */
typedef struct {
    Point origin, right, up, forward;
    Color paint, glass, dark, trim;
} Model;
static Model car;

static Point pt(float x, float y, float z)
{
    return offset(car.origin,
                  car.right.x*x + car.up.x*y + car.forward.x*z,
                  car.right.y*x + car.up.y*y + car.forward.y*z,
                  car.right.z*x + car.up.z*y + car.forward.z*z);
}

static void model(Point origin, float angle, float pitch, float roll, Color paint)
{
    float cs = cosf(angle), sn = sinf(angle);
    car = (Model){
        .origin = origin,
        .right = {cs,roll,-sn},
        .up = {-roll*cs-pitch*sn,1,roll*sn-pitch*cs},
        .forward = {sn,pitch,cs},
        .paint = paint,
        .glass = mix(0x152239,V.pal.sky,.13f),
        .dark = 0x121324,
        .trim = 0x252635
    };
}

/* The rear face, anchored on the centre of a panel. */
static void back(float x, float y, float z, float w, float h, Color col)
{
    float a = x-w*.5f, b = x+w*.5f;
    quad(pt(a,y,z),pt(b,y,z),pt(b,y+h,z),pt(a,y+h,z),col);
}

static void horizontal(float x, float y, float z, float w, float d, Color col)
{
    quad(pt(x-w*.5f,y,z),pt(x+w*.5f,y,z),pt(x+w*.5f,y,z+d),pt(x-w*.5f,y,z+d),col);
}

static void box(float x, float y, float z, float w, float h, float d, Color c)
{
    back(x,y,z,w,h,c);
    horizontal(x,y+h,z,w,d,tint(c,1.24f));
    horizontal(x,y,z,w,d,tint(c,.59f));
    for (int s = -1; s <= 1; s += 2) {
        float u = x+s*w*.5f;
        quad(pt(u,y,z),pt(u,y+h,z),pt(u,y+h,z+d),pt(u,y,z+d),tint(c,s>0?1.06f:.82f));
    }
}

static void tyre(float x, float y, float z, float radius, float width, bool detail)
{
    float inner = x - copysignf(width,x);
    int sides = detail ? 20 : 10;
    Point centre = pt(x,y,z);
    Point hub = pt(x+.01f,y,z);
    for (int i = 0; i < sides; ++i) {
        float a = i*6.2831853f/sides, b = (i+1)*6.2831853f/sides;
        float v = sinf(a)*radius, u = cosf(a)*radius;
        float vv = sinf(b)*radius, uu = cosf(b)*radius;
        Point p = pt(x,y+v,z+u), q = pt(x,y+vv,z+uu);
        quad(p,q,pt(inner,y+vv,z+uu),pt(inner,y+v,z+u),u>0 ? 0x10111d : 0x181825);
        triangle(p,q,centre,0x10101b);
        if (x < 0 || !detail) continue;
        float rx = x+.005f;
        Point m = pt(rx,y+v*.704f,z+u*.704f);
        Point n = pt(rx,y+vv*.704f,z+uu*.704f);
        triangle(m,n,hub,0x272535);
        quad(m,n,pt(rx,y+vv*.82f,z+uu*.82f),pt(rx,y+v*.82f,z+u*.82f),u<0?0x928796:0xc2c1c7);
        if ((i&3) == 0) {
            triangle(hub,pt(x+.013f,y+v*.71f,z+u*.71f),
                     pt(x+.013f,y+vv*.72f,z+uu*.72f),0xe1d8d0);
            triangle(hub,pt(x+.014f,y+v*.34f,z+u*.34f),
                     pt(x+.014f,y+vv*.73f,z+uu*.73f),0x897982);
        }
    }
}

static void roundel(float x, float y, float z, float radius, Color color)
{
    Point p = pt(x,y,z);
    for (int i = 0; i < 12; ++i) {
        float a = i*6.2831853f/12, b = (i+1)*6.2831853f/12;
        triangle(p,pt(x+radius*cosf(a),y+radius*sinf(a),z),
                 pt(x+radius*cosf(b),y+radius*sinf(b),z), color);
    }
}

static void plate(void)
{
    /* Tiny stamped PLEB lettering, legible even on the chase camera. */
    static const unsigned mask[] = {7,5,7,4,4, 4,4,4,4,7, 7,4,6,4,7, 6,5,6,5,6};
    back(0,.335f,-2.204f,.548f,.20f,car.dark);
    back(0,.354f,-2.21f,.487f,.162f,0xffe7af);
    for (int i = 0; i < ARRAY_COUNT(mask); ++i) {
        for (int x = 0; x < 3; ++x) {
            if (mask[i] & (4 >> x))
                back((i/5*4+x-7)*.026f,.371f+(4-i%5)*.026f,-2.216f,.027f,.027f,car.dark);
        }
    }
}

static void glasshouse(void)
{
    Color body = car.paint;
    Color glass = car.glass;
    Color horizon = mix(V.pal.mid,V.pal.horizon,.32f);
    Color shine = mix(glass,horizon,.65f);
    /* Raked rear window, roof, then windscreen. */
    quad(pt(-.86f,.89f,-1.62f),pt(.86f,.89f,-1.62f),
         pt(.692f,1.355f,-.54f),pt(-.692f,1.355f,-.54f),tint(body,1.21f));
    quad(pt(-.764f,.916f,-1.595f),pt(.764f,.916f,-1.595f),
         pt(.634f,1.354f,-.584f),pt(-.634f,1.354f,-.584f),glass);
    quad(pt(-.719f,1.081f,-1.23f),pt(.719f,1.081f,-1.23f),
         pt(.633f,1.358f,-.59f),pt(-.633f,1.358f,-.59f),mix(glass,V.pal.sky,.52f));
    quad(pt(-.667f,1.31f,-.725f),pt(.642f,1.31f,-.725f),
         pt(.632f,1.357f,-.612f),pt(-.634f,1.357f,-.612f),shine);
    for (int i = 0; i < 5; ++i) {
        float z = -1.503f + .17f*i, y = .977f + .074f*i;
        float half = .747f - .022f*i;
        quad(pt(-half,y,z),pt(half,y,z),pt(half-.006f,y+.011f,z+.051f),
             pt(-half+.006f,y+.011f,z+.051f),car.dark);
    }
    horizontal(0,1.355f,-.54f,1.384f,.866f,tint(body,1.32f));
    horizontal(0,1.361f,-.42f,1.25f,.66f,tint(body,1.12f));
    quad(pt(-.692f,1.355f,.326f),pt(.692f,1.355f,.326f),
         pt(.871f,.825f,1.17f),pt(-.871f,.825f,1.17f),shine);
    for (int s = -1; s <= 1; s += 2) {
        Point a = pt(s*.86f,.89f,-1.62f), b = pt(s*.692f,1.355f,-.54f);
        Point c = pt(s*.692f,1.355f,.326f), d = pt(s*.871f,.825f,1.17f);
        quad(a,b,c,d,tint(body,.92f));
        /* Close the beltline all the way around the cabin. */
        quad(a,d,pt(s*.872f,.758f,1.17f),pt(s*.866f,.821f,-1.62f),body);
        quad(pt(s*.867f,.875f,-.978f),pt(s*.726f,1.307f,-.501f),
             pt(s*.726f,1.307f,.303f),pt(s*.884f,.857f,1.04f),glass);
        quad(pt(s*.789f,1.158f,-.527f),pt(s*.736f,1.3f,-.489f),
             pt(s*.736f,1.3f,.307f),pt(s*.789f,1.143f,.488f),mix(glass,V.pal.mid,.41f));
        quad(pt(s*.885f,.879f,-.554f),pt(s*.733f,1.32f,-.45f),
             pt(s*.733f,1.32f,-.36f),pt(s*.885f,.879f,-.44f),car.dark);
        box(s*.94f,.882f,.688f,.22f,.059f,.124f,car.trim);
        box(s*1.123f,.913f,.627f,.254f,.135f,.159f,body);
        back(s*1.123f,.934f,.616f,.201f,.088f,shine);
    }
}

static void coachwork(void)
{
    static const struct {float z, w, y;} ring[] = {
        {-2.13f,.944f,.90f}, {-1.82f,1.037f,.948f}, {-1.23f,1.05f,.954f},
        {-.74f,.99f,.893f}, {.71f,.977f,.866f}, {1.39f,1.018f,.841f},
        {1.92f,.96f,.694f}, {2.10f,.865f,.503f}
    };
    Color body = car.paint;
    for (int i = 1; i < ARRAY_COUNT(ring); ++i) {
        float a = ring[i-1].z, b = ring[i].z;
        float y = ring[i-1].y, h = ring[i].y;
        float w = ring[i-1].w, u = ring[i].w;
        quad(pt(-w+.12f,y,a), pt(w-.12f,y,a), pt(u-.12f,h,b), pt(-u+.12f,h,b), tint(body,1.18f));
        for (int s = -1; s <= 1; s += 2) {
            Color c = tint(body,s>0?1.01f:.81f);
            quad(pt(s*(w-.12f),y,a), pt(s*w,y-.082f,a),
                 pt(s*u,h-.082f,b), pt(s*(u-.12f),h,b),tint(c,1.39f));
            quad(pt(s*w,y-.082f,a),pt(s*w,.416f,a),pt(s*u,.416f,b),
                 pt(s*u,h-.082f,b),i==2 || i==5 ? tint(c,.94f):c);
            quad(pt(s*w,.416f,a),pt(s*(w-.05f),.17f,a),
                 pt(s*(u-.05f),.17f,b),pt(s*u,.416f,b),tint(c,.68f));
            quad(pt(s*(w+.006f),.42f,a),pt(s*(w+.006f),.465f,a),
                 pt(s*(u+.006f),.465f,b),pt(s*(u+.006f),.42f,b),car.trim);
        }
    }
    for (int s = -1; s <= 1; s += 2) {
        box(s*.968f,.134f,-.994f,.13f,.096f,2.061f,tint(body,.58f));
        quad(pt(s*1.031f,.53f,-.877f),pt(s*1.031f,.761f,-.79f),
             pt(s*1.006f,.709f,-.218f),pt(s*1.011f,.59f,-.38f),car.dark);
        box(s*.986f,.772f,-.285f,.036f,.053f,.223f,car.trim);
        for (int j = 0; j < 2; ++j) {
            float z = j == 0 ? -1.334f : 1.348f;
            tyre(s*(j ? 1.037f : 1.069f),.351f,z,.353f,.333f,V.showroom);
        }
    }
    glasshouse();
    /* Rear valance, inset light bar, paired exhausts, wing and its stays. */
    back(0,.16f,-2.13f,1.895f,.74f,tint(body,.79f));
    for (int s = -1; s <= 1; s += 2) {
        triangle(pt(s*.94f,.819f,-2.137f),pt(s*.814f,.90f,-2.137f),pt(s*.94f,.90f,-2.137f),body);
        box(s*.79f,.017f,-1.513f,.443f,.31f,.486f,0x11121c);
    }
    box(0,.268f,-2.19f,1.983f,.296f,.236f,tint(body,.82f));
    back(0,.595f,-2.135f,1.833f,.262f,car.dark);
    back(0,.523f,-2.196f,1.96f,.066f,car.dark);
    box(0,.117f,-2.178f,1.88f,.155f,.334f,car.dark);
    box(0,.191f,-2.203f,1.92f,.047f,.057f,car.trim);
    for (int j = -2; j <= 2; ++j)
        box(j*.17f,.069f,-2.216f,.03f,.144f,.29f,car.trim);
    plate();
    for (int s = -1; s <= 1; s += 2) {
        bool brake = G.phase != IDLE && (G.car.braking || G.car.health <= 0);
        Color red = brake ? 0xffb19b : 0xff3338;
        back(s*.618f,.622f,-2.145f,.52f,.204f,0x92162a);
        for (int i = 0; i < 3; ++i) {
            float x = s*(.452f+i*.161f);
            back(x,.65f,-2.154f,.141f,.149f,red);
            back(x,.749f,-2.164f,.139f,.046f,brake ? 0xfff7c8 : 0xff9682);
        }
        back(s*.862f,.645f,-2.16f,.052f,.15f,0xffad3e);
        for (int i = 0; i < 4; ++i)
            back(s*.598f,.332f+i*.042f,-2.196f,.444f,.023f,car.dark);
        roundel(s*.636f,.21f,-2.22f,.108f,0x9797ac);
        roundel(s*.636f,.21f,-2.23f,.081f,0x090a19);
        box(s*.684f,.915f,-1.935f,.068f,.185f,.19f,car.dark);
        box(s*.99f,1.034f,-2.094f,.063f,.14f,.339f,tint(body,.9f));
    }
    box(0,1.064f,-2.061f,1.953f,.072f,.254f,car.trim);
    horizontal(0,1.143f,-2.061f,1.97f,.18f,tint(body,1.17f));
    back(0,1.096f,-2.068f,1.95f,.043f,body);
    back(0,.878f,-2.136f,1.8f,.021f,tint(body,1.26f));
    back(0,.676f,-2.142f,.2f,.037f,0x97929d);
    back(0,.734f,-2.143f,.16f,.037f,0xffc15b);
    if (G.car.boosting) {
        for (int s = -1; s <= 1; s += 2) {
            float x = s*.636f;
            float f = opt(OPT_MOTION) ? 1 : 1 + .18f*sinf(G.ticks*1.3f+s);
            for (int j = 0; j < 3; ++j) {
                float w = .17f-j*.044f;
                triangle(pt(x-w,.224f,-2.242f-j*.04f),pt(x+w,.224f,-2.242f-j*.04f),
                         pt(x,.123f+j*.035f,-2.34f-(1.45f-j*.32f)*f),
                         j==0?0x2678ff:j==1?0x58f4ff:0xffffe0);
            }
        }
    }
}

static void shadow(float w, float l, Color color)
{
    /* Three bevelled penumbras ground the wheels without projecting a
     * second car-sized rectangle in the air. */
    for (int j = 0; j < 3; ++j) {
        float f = 1.04f - .096f*j;
        float h = .026f + .009f*j;
        Color shade = mix(color,V.pal.road,(2-j)*.23f);
        float hw = w*f, len = l*f;
        horizontal(0,h,-len*.69f,hw*2,len*1.38f,shade);
        for (int s = -1; s <= 1; s+=2)
            quad(pt(-hw,h,s*len*.69f),pt(hw,h,s*len*.69f),
                 pt(.73f*hw,h,s*len),pt(-.73f*hw,h,s*len),shade);
    }
}

/* Fewer panels at traffic scale, distinct silhouettes and reflectors. */
static void traffic(const Traffic *t)
{
    /* Slide a struck vehicle onto the shoulder and let the chase camera
     * pass it. This is cosmetic and ends before contact grace expires. */
    float distance = t->z, spin = 0;
    if (t->hit) {
        if (opt(OPT_MOTION)) return;
        float age = (t->hitTicks + G.endTicks)*TICK_DT;
        spin = clampf(age*2.35f,0,1);
        distance -= fmaxf(0,age-.12f)*20;
    }
    Slice g = sample_road(G.distance+distance);
    float x = traffic_x(t), w = vehicle_half_width(t->type), l = vehicle_half_length(t->type);
    x += (G.sparkSide*(g.half+.18f) - x)*spin*(2-spin);
    Point p = at(g,x,ramp_lift(g.z,x));
    if (!visible(p, w+1, 3.6f) || p.z < 2) return;
    Color body = fog(mix(t->color,0x1f2151,V.night*.33f),p.z*.84f);
    float turn = G.sparkSide*spin*(1-spin)*1.43f;
    model(p,atanf(g.angle)+turn,g.slope,0,body);
    shadow(w*1.12f,l*1.07f,fog(0x282433,p.z));
    Color dark = fog(0x1d1a2d,p.z);
    Color glass = fog(mix(0x152139,V.pal.sky,.33f),p.z);
    Color light = fog(0xffc69a,p.z);
    Color bumper = fog(0x393948,p.z);
    float h = t->type == TRUCK ? 1.07f : .88f;
    box(0,.21f,-l,2*w,h-.21f,2*l,body);
    box(0,.23f,-l-.048f,2*w,.16f,.131f,bumper);
    for (int s = -1; s <= 1; s += 2) {
        box(s*(w-.162f),0,-l+.24f,.37f,.51f,.76f,dark);
        box(s*(w-.162f),0,l-1,.37f,.51f,.76f,dark);
        back(s*w*.679f,.486f,-l-.048f,w*.49f,.208f,dark);
        back(s*w*.679f,.516f,-l-.052f,w*.43f,.148f,fog(0xff3536,p.z));
        back(s*w*.79f,.573f,-l-.058f,w*.15f,.066f,light);
    }
    back(0,.463f,-l-.052f,.386f,.16f,light);
    if (p.z < 42) {
        for (int s = -1; s <= 1; s += 2) {
            float z = l-1.02f;
            tyre(s*(w+.034f),.328f,z,.335f,.232f,false);
            tyre(s*(w+.034f),.328f,-z,.335f,.232f,false);
            box(s*(w+.023f),.98f,z-.21f,.161f,.137f,.135f,bumper);
            box(s*w,.312f,-z,.022f,.082f,z*2,bumper);
        }
    }
    if (t->type == TRUCK) {
        box(0,h,l-2.1f,w*1.9f,1.78f,2.08f,body);
        box(0,h,-l+.01f,w*2,2.32f,4.98f,fog(mix(0xdcdce5,0x535476,V.night),p.z));
        back(0,h+.17f,-l-.02f,w*1.89f,1.94f,body);
        back(0,h+.24f,-l-.024f,w*1.9f,.31f,light);
        back(0,h+.17f,-l-.03f,.06f,1.94f,bumper);
        if (p.z < 65) {
            for (int j = 0; j < 3; ++j)
                back(0,h+.75f+j*.38f,-l-.029f,w*1.81f,.038f,tint(body,.74f));
            for (int s = -1; s <= 1; s += 2) {
                back(s*.49f,h+.19f,-l-.044f,.044f,1.92f,bumper);
                back(s*.42f,h+.61f,-l-.062f,.21f,.084f,light);
                back(s*.96f,h+.18f,-l-.049f,.083f,.29f,0xff432c);
                box(s*.987f,h+.6f,l-1.918f,.33f,.814f,1.53f,glass);
                box(s*w,h+.87f,-l+.022f,.021f,.363f,4.95f,body);
            }
        }
        for (int s = -1; s <= 1; s+=2)
            back(s*.88f,h+2.15f,-l-.02f,.27f,.09f,0xff7742);
    } else if (t->type == VAN) {
        box(0,h,-l+.07f,w*1.90f,1.3f,3.99f,body);
        back(0,1.13f,-l+.04f,w*1.72f,.83f,glass);
        back(0,1.13f,-l+.028f,.054f,.83f,body);
        back(0,.97f,-l+.044f,.34f,.051f,bumper);
        for (int s = -1; s <= 1; s += 2) {
            box(s*w*.95f,1.145f,-l+.241f,.033f,.785f,3.57f,glass);
            box(s*w*.96f,1.145f,.297f,.044f,.79f,.177f,body);
            back(s*w*.91f,1.135f,-l+.026f,.074f,.367f,0xff484a);
        }
        back(0,1.84f,-l+.024f,w*1.72f,.099f,mix(glass,light,.33f));
    } else {
        quad(pt(-w*.85f,h,-l*.71f),pt(w*.85f,h,-l*.71f),
             pt(w*.67f,1.51f,-.624f),pt(-w*.67f,1.51f,-.624f),glass);
        horizontal(0,1.51f,-.63f,1.37f,1.26f,tint(body,1.31f));
        quad(pt(-.631f,1.51f,.628f),pt(.631f,1.51f,.628f),
             pt(w*.85f,h,1.37f),pt(-w*.85f,h,1.37f),glass);
        back(0,.688f,-l-.03f,1.65f,.046f,tint(body,.68f));
        for (int s = -1; s <= 1; s+=2)
            quad(pt(s*w*.85f,h,-l*.71f),pt(s*w*.67f,1.51f,-.624f),
                 pt(s*w*.67f,1.51f,.63f),pt(s*w*.85f,h,1.37f),glass);
    }
    for (int s=-1; s<=1; s+=2)
        lamp_glow(pt(s*w*.679f,.59f,-l-.061f),.53f,0xff341f,.45f);
}

void vehicles(void)
{
    if (!V.showroom)
        for (int i = 0; i < MAX_TRAFFIC; ++i)
            if (G.traffic[i].active) traffic(&G.traffic[i]);
    int paint = G.profile.paint;
    if (G.menu.page == GARAGE && !G.menu.tab && G.menu.row < PAINTS)
        paint = G.menu.row;
    Slice s = sample_road(V.distance);
    Point base = at(s,G.car.x,0);
    float yaw = G.car.yaw;
    if (V.showroom)
        yaw = .81f + .097f * sinf(V.time*.4f);
    model(base,yaw,s.slope,0,0);
    Color pavement = V.pal.road;
    float size = 1 - .082f*G.car.lift;
    shadow(1.23f*size,2.48f*size,mix(0x10101c,pavement, .08f + .17f*G.car.lift));
    float rise = G.car.airborne ? G.car.lift : ramp_lift(V.distance,G.car.x);
    float pitch = s.slope + G.car.pitch;
    if (rise > 0 && !G.car.airborne) pitch += .033f;
    Color body = mix(paint_colors[paint],0x232553,.16f*V.night);
    model(offset(base,0,rise+.036f,0),yaw,pitch,G.car.roll,body);
    coachwork();
    for (int side=-1; side<=1; side+=2) {
        lamp_glow(pt(side*.62f,.73f,-2.18f),.46f,0xff412f,G.car.braking?.67f:.32f);
        if (G.car.boosting) lamp_glow(pt(side*.636f,.21f,-2.29f),.51f,0x46caff,.45f);
    }
}

void effects(void)
{
    if (V.showroom || opt(OPT_MOTION)) return;
    if (G.car.boosting) {
        for (unsigned i = 0; i < 24; ++i) {
            unsigned r = road_hash(i+731u);
            float k = ((r%83) + G.ticks*3%83)%83 / 83.f;
            float u = (i&1 ? -1.f : 1.f) * (.28f + k*.35f);
            float v = ((r>>9)%110)*.01f - .36f;
            float x = V.cx+u*V.w, y = V.cy+v*V.h;
            line(x,y,x+u*V.w*.073f,y+v*V.h*.073f,1.6f,0x99f7ff,.32f);
        }
    }
    if (G.sparks > 0 || G.car.shoulder) {
        Pixel a = project(pt(0,.4f,-1.94f));
        float side = G.sparks ? G.sparkSide : (G.car.x < 0 ? -1.f : 1.f);
        for (unsigned i = 0; i < 27; ++i) {
            unsigned r = road_hash(i+301u);
            float t = G.sparks ? 1 - G.sparks/26.f : ((G.ticks + i*5) % 20) / 20.f;
            float dx = side * (r%187) * V.h*.0014f;
            float dy = ((int)((r>>10)%116)-90)*V.h*.003f;
            float x = a.x+side*a.scale+dx*t;
            float y = a.y+(dy+V.h*t*.26f)*t;
            if (G.sparks) line(x,y,x+dx*.07f,y+dy*.07f,2.f,i%2 ? 0xffce34:0xfff6d9,1-t);
            else oval(x,y,3+t*9,4+t*7,V.pal.sand,(1-t)*.33f);
        }
    }
}
