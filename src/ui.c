#include "type.h"
#include <stdio.h>
#include <string.h>

#define INK 0x10182e
#define DEEP 0x0b1022
#define PAPER 0xfff9e9
#define ICE 0x58ecd7
#define GOLD 0xffce43
#define CORAL 0xff6263
#define MUTED 0xa8bfd0

static const char *const medal_names[] = {"-", "Bronze", "Silver", "Gold"};

/* Menu coordinates use a 1000 x 620 safe area. Wide windows gain more
 * roadside view; the type and controls stay together. */
static float u, ox, oy;

static void text(float x, float y, float h, const char *s, Color c, int style)
{
    label(ox+x*u, oy+y*u, fmaxf(7,h*u), s,c,style);
}

static void plate(float x, float y, float w, float h, Color c, float a)
{
    rect(ox+x*u, oy+y*u, w*u, h*u, c, a);
}

static void slash(float x, float y, float w, float h, float cut, Color c, float a)
{
    x = ox+x*u; y = oy+y*u; w *= u; h *= u; cut *= u;
    poly(x+cut,y,x+w,y,x+w-cut,y+h,x,y+h,c,a);
}

static void stripe(float x, float y, float w, float h, Color c)
{
    slash(x,y,w,h,h*.22f,c,1);
}

static void arrow(float x, float y, float size, int s, Color col)
{
    x = ox+x*u; y = oy+y*u; size *= u;
    for (int i = -1; i <= 1; i+=2)
        poly(x-s*size*.49f,y+i*size*.5f, x,y+i*size*.5f,
             x+s*size*.4f,y,x-s*size*.09f,y,col,1);
}

static void focus(float x, float y, float w, float h)
{
    slash(x,y,w,h,10,GOLD,1);
    arrow(x+21,y+h*.5f,16,1,INK);
}

static void side_panel(void)
{
    float x = ox+378*u;
    float d = u*49;
    float skew = fminf(oy*.08f,28*u);
    poly(0,0,x+d+skew,0,x-skew,V.h,0,V.h,DEEP,.962f);
    poly(x+d+skew,0,x+d+skew+5*u,0,x-skew+5*u,V.h,x-skew,V.h,GOLD,1);
    poly(x+d+skew+9*u,0,x+d+skew+19*u,0,x-skew+19*u,V.h,x-skew+9*u,V.h,CORAL,.95f);
    for (int i=0; i<10; ++i)
        for (int j=0; j<13; ++j) {
            if ((i+j)%2 == 0)
                slash(20*j-32,20*i-30,24,20,4,0x38617c,.12f*(10-i)/10);
        }
}

/* Small inline keycaps, drawn with the same pixels as the gauges. */
static float keycap(float x, float y, const char *key, const char *action)
{
    float w = text_width(key,14)+16;
    plate(x,y,w,24,0x344360,1);
    plate(x,y+22,w,2,0x6a809b,1);
    text(x+w*.5f,y+4,14,key,PAPER,CENTER|BOLD);
    text(x+w+10,y+5,14,action,PAPER,LEFT);
    return x+w+text_width(action,14)+40;
}

static void footer(void)
{
    float x = 34, y = (V.h-oy)/u - 37;
    rect(0,oy+(y-13)*u,V.w,51*u,DEEP,.97f);
    bool home = G.menu.page == HOME;
    if (home || G.menu.page == SETTINGS || G.menu.page == PAUSE ||
        (G.menu.page == GARAGE && !G.menu.tab)) {
        x = keycap(x,y,"W S","Move");
        if (home && G.menu.row < MODES) x = keycap(x,y,"A D","Difficulty");
        if (G.menu.page == GARAGE) x = keycap(x,y,"TAB","Records");
        if (G.menu.page == SETTINGS) {
            x = keycap(x,y,"A D","Change");
            x = keycap(x,y,"TAB","Page");
        }
    }
    if (G.menu.page == CONFIRM || G.menu.page == SUMMARY) x = keycap(x,y,"A D","Choose");
    if (G.menu.page != GUIDE)
        x = keycap(x,y,"Enter",home && G.menu.row<MODES ? "Drive" : "Select");
    if (!home) keycap(x,y,"Esc",G.menu.page == PAUSE ? "Resume" : "Back");
    else if (G.readOnly) text((V.w-ox)/u-29,y+5,14,"Session only",GOLD,RIGHT);
    else keycap((V.w-ox)/u-183,y,"M",opt(OPT_MUTE) ? "Unmute" : "Mute");
}

static void main_menu(void)
{
    side_panel();
    wordmark(ox+41*u,oy+38*u,332*u);
    for (int i=0; i<menu_count(); ++i) {
        float y = 211+i*43;
        bool selected = G.menu.row == i;
        if (selected) focus(31,y,329,39);
        text(71,y+11,17,menu_label(i),selected?INK:PAPER,BOLD|ITALIC);
        if (selected && i < MODES) {
            arrow(242,y+20,11,-1,INK);
            text(290,y+13,13,level_names[G.profile.level],INK,CENTER|BOLD);
            arrow(336,y+20,11,1,INK);
        }
    }
    plate(42,489,296,2,0x364057,1);
    if (G.menu.row < MODES) {
        bool timed = G.menu.row == TOUR && G.profile.level != CRUISE;
        const Record *r = &G.profile.records[G.menu.row][G.profile.level];
        text(44,507,14,G.menu.row == TOUR ? "6 km  /  4 districts" : "No finish line",ICE,BOLD);
        text(44,535,14,timed ? "Beat the clock to each gate." :
             G.menu.row == TOUR ? "No clock. Light traffic." : "Keep your hull intact.",PAPER,LEFT);
        if (r->meters > 0) {
            char best[48], time[24];
            format_time(r->time,time,sizeof time);
            if (r->time) snprintf(best,sizeof best,"Best  %s",time);
            else snprintf(best,sizeof best,"Best  %.2f km",r->meters/1000.f);
            float w = text_width(best,14)+46;
            float right = (V.w-ox)/u-16;
            slash(right-w,23,w,36,9,DEEP,.91f);
            text(right-22,34,14,best,GOLD,RIGHT|BOLD);
        }
    } else {
        static const char *const desc[] = {
            "Paints and personal records", "Controls and race rules",
            "Driving, display and audio", "Return to the terminal"
        };
        text(44,510,13,desc[G.menu.row-2],ICE,LEFT);
    }
}

static void garage(void)
{
    side_panel();
    text(37,42,32,"Garage",PAPER,ITALIC|BOLD);
    text(42,98,13,"Choose a paint",ICE,BOLD);
    for (int i=0; i<menu_count(); ++i) {
        float y = 130+i*35;
        bool selected = i == G.menu.row;
        bool open = i == PAINTS || paint_open(i);
        Color ink = selected ? INK : open ? PAPER : MUTED;
        if (selected) focus(31,y,325,33);
        if (i < PAINTS) {
            stripe(68,y+9,28,17,paint_colors[i]);
            if (i == G.profile.paint) text(329,y+12,11,"On",ink,RIGHT|BOLD);
            if (!open) text(329,y+12,11,"Locked",ink,RIGHT);
        }
        text(i<PAINTS ? 110:68,y+10,15,menu_label(i),ink,BOLD);
    }
    if (G.menu.row < PAINTS) text(44,466,14,paint_goals[G.menu.row],ICE,BOLD);
    else if (G.menu.row == PAINTS) text(44,466,14,"All personal bests",ICE,BOLD);
    char buf[48];
    snprintf(buf,sizeof buf,"%d  tour finish%s",G.profile.finishes,G.profile.finishes==1?"":"es");
    text(44,501,13,buf,PAPER,LEFT);
    snprintf(buf,sizeof buf,"Best chain  %d",G.profile.bestChain);
    text(44,529,13,buf,PAPER,LEFT);
}

static void modal(float x, float y, float w, float h, const char *title, Color c)
{
    rect(0,0,V.w,V.h,0x050b21,.55f);
    plate(x+8,y+10,w,h,DEEP,.7f);
    plate(x,y,w,h,INK,.985f);
    plate(x,y,w,5,c,1);
    text(x+37,y+34,29,title,PAPER,BOLD|ITALIC);
    for (int i=0; i<3; ++i) stripe(x+w-105+i*22,y+30,25,37,i==0?CORAL:i==1?0xff904d:GOLD);
    plate(x+32,y+87,w-64,2,0x394760,1);
}

static void records(void)
{
    modal(82,24,836,520,"Personal bests",GOLD);
    char buf[64];
    for (int m=0; m<MODES; ++m) {
        int y = 130 + m*143;
        text(127,y,15,mode_names[m],ICE,BOLD);
        text(453,y,14,"Score",MUTED,RIGHT);
        text(647,y,14,"Distance",MUTED,RIGHT);
        if (m==TOUR) {
            text(783,y,14,"Time",MUTED,RIGHT);
            text(879,y,14,"Medal",MUTED,RIGHT);
        }
        for (int l=0; l<LEVELS; ++l) {
            float row = y+31+l*31;
            const Record *r = &G.profile.records[m][l];
            if (l == 1) plate(120,row-6,760,27,0x1c2944,1);
            text(135,row,15,level_names[l],PAPER,BOLD);
            snprintf(buf,sizeof buf,"%d",r->score);
            text(453,row,15,r->score ? buf : "-",PAPER,RIGHT);
            snprintf(buf,sizeof buf,"%.2f km",r->meters/1000.);
            text(647,row,15,r->meters ? buf : "-",PAPER,RIGHT);
            if (m==TOUR) {
                format_time(r->time,buf,sizeof buf);
                text(783,row,14,r->time ? buf : "-",PAPER,RIGHT);
                int rank = l == CRUISE ? 0 : medal(r->time);
                text(879,row,14,medal_names[rank],rank==3?GOLD:PAPER,RIGHT|BOLD);
            }
        }
    }
    plate(124,407,753,2,0x394760,1);
    snprintf(buf,sizeof buf,"Finishes  %d     Chain  %d     Jumps  %d",
             G.profile.finishes,G.profile.bestChain,G.profile.bestAir);
    text(500,427,14,buf,ICE,CENTER|BOLD);
    focus(369,473,262,42);
    text(506,486,15,menu_label(0),INK,CENTER|BOLD);
}

static void pause_menu(void)
{
    modal(258,42,484,492,"Paused",GOLD);
    char info[64];
    snprintf(info,sizeof info,"%s   /   %.2f km",district_names[district_at(G.distance)],G.distance/1000.);
    text(500,153,15,info,ICE,CENTER|BOLD);
    for (int i=0; i<menu_count(); ++i) {
        float y = 193+i*52;
        if (i == G.menu.row) focus(307,y,386,46);
        text(364,y+14,18,menu_label(i),i==G.menu.row?INK:PAPER,BOLD|ITALIC);
    }
}

static void settings_menu(void)
{
    modal(170,28,660,516,"Settings",ICE);
    for (int i=0; i<menu_count(); ++i) {
        float y = 135+i*49;
        bool active = i == G.menu.row;
        Color col = active ? INK : (i == 0 ? ICE : PAPER);
        if (active) focus(204,y,592,42);
        if (i == 0) {
            text(500,y+13,16,menu_label(i),col,CENTER|BOLD);
            arrow(378,y+21,15,-1,col);
            arrow(622,y+21,15,1,col);
        } else {
            text(247,y+13,16,menu_label(i),col,BOLD);
            int id = menu_setting(i);
            if (id < 0) continue;
            char value[24];
            setting_value((Option)id,value,sizeof value);
            text(676,y+13,16,value,active?INK:ICE,CENTER|BOLD);
            arrow(587,y+21,12,-1,col);
            arrow(767,y+21,12,1,col);
            if (id >= OPT_ENGINE && id <= OPT_MUSIC) {
                for (int j=0; j<10; ++j) {
                    Color bar = j < opt((Option)id) ? (active ? INK : ICE) :
                                                        (active ? 0xe3a839 : 0x334465);
                    stripe(405+14*j,y+15,13,12,bar);
                }
            }
        }
    }
    int id = menu_setting(G.menu.row);
    if (menu_setting(1) == OPT_MUTE && (pd_sound_unavailable() || opt(OPT_MUTE))) {
        text(500,450,14,pd_sound_unavailable() ? "Audio output unavailable" :
             "Muted   /   M to listen",GOLD,CENTER|BOLD);
    }
    const char *help = id>=0 ? settings[id].hint :
                       G.menu.row == 0 ? "Left and right change page." :
                       G.readOnly ? "Changes last for this session." : "Changes save automatically.";
    text(500,503,14,help,MUTED,CENTER);
}

static void guide(void)
{
    modal(107,23,786,523,"How to play",ICE);
    static const char *const keys[][2] = {
        {"W / Up","Accelerate"}, {"S / Down","Brake"},
        {"A D / Arrows","Steer"}, {"Space","Boost"},
        {"Esc / P","Pause"}, {"M","Mute"}
    };
    for (int i=0; i<6; ++i) {
        float x = i%2 ? 515 : 149, y = 136 + (i/2)*43;
        text(x,y,15,keys[i][0],GOLD,BOLD);
        text(x+165,y,15,keys[i][1],PAPER,LEFT);
    }
    plate(145,266,708,2,0x394760,1);
    text(149,292,15,"Coast Tour",ICE,BOLD);
    text(149,322,14,"Race 6 km through four gates. Cruise has no clock.",PAPER,LEFT);
    text(149,348,14,"Sport + Pro    Gold 1:41     Silver 1:54",PAPER,LEFT);
    text(149,395,15,"Both modes",ICE,BOLD);
    text(149,425,14,"Chain clean passes. Close calls refill more boost.",PAPER,LEFT);
    text(149,451,14,opt(OPT_UNITS) ? "Take gold ramps at 63 MPH. Gates repair your hull." :
         "Take gold ramps at 101 KM/H. Gates repair your hull.",PAPER,LEFT);
    text(149,487,14,"In Endless, chase your best score on a fresh road.",PAPER,LEFT);
}

static void buttons(float y)
{
    float w = menu_count()==2 ? 235 : 192;
    for (int i=0; i<menu_count(); ++i) {
        float x = 500-menu_count()*w*.5f+i*w;
        bool selected = i == G.menu.row;
        slash(x,y,w-4,45,11,selected?GOLD:0x253451,1);
        text(x+w*.5f,y+15,15,menu_label(i),selected?INK:PAPER,CENTER|BOLD);
    }
}

static void confirm_menu(void)
{
    bool quit = G.menu.action == QUIT;
    const char *heading = quit ? "Quit game?" :
                          G.menu.action == RESTART ? "Restart?" : "Leave run?";
    modal(189,159,622,245,heading,CORAL);
    const char *msg = G.phase != DRIVING ? "Return to the terminal." :
        G.menu.action == RESTART ? "Start this route again from the first gate." :
        "This ends the current drive.";
    text(500,278,14,msg,PAPER,CENTER);
    buttons(323);
}

static void result(const char *title, const char *value, float y)
{
    text(221,y,16,title,MUTED,LEFT);
    text(777,y,16,value,PAPER,RIGHT|BOLD);
}

static void summary(void)
{
    bool success = G.outcome == COMPLETED;
    const Record *rec = &G.profile.records[G.mode][G.profile.level];
    modal(155,24,690,520,success?"Tour complete":G.outcome==WRECKED?"Wrecked":"Time up",success?GOLD:CORAL);
    char buf[80], current[32], best[32];
    format_time(G.ticks,current,sizeof current);
    format_time(rec->time,best,sizeof best);
    if (success && G.profile.level != CRUISE) {
        int rank = medal(G.ticks);
        snprintf(buf,sizeof buf,"%s medal   /   %s",medal_names[rank],current);
    } else snprintf(buf,sizeof buf,"%.2f km   /   %s",G.distance/1000.,current);
    text(500,141,23,buf,GOLD,CENTER|BOLD|ITALIC);
    snprintf(buf,sizeof buf,"%d",G.score);
    result(G.newRecord ? "New high score" : "Score",buf,199);
    if (success) result(G.newTime?"New best time":"Best time",best,238);
    else {
        snprintf(buf,sizeof buf,"%d",rec->score);
        result("Best score",buf,238);
    }
    snprintf(buf,sizeof buf,"%d   /   %d",G.passes,G.nearPasses);
    result("Passes / close calls",buf,277);
    snprintf(buf,sizeof buf,"%d   /   %d",G.jumps,G.bestChain);
    result("Jumps / best chain",buf,316);
    plate(217,359,563,2,0x394760,1);
    if (G.unlocked) {
        int count = 0, last = 0;
        for (int i=0; i<PAINTS; ++i)
            if (G.unlocked & (1u<<i)) { ++count; last=i; }
        if (count==1) snprintf(buf,sizeof buf,"Paint unlocked    %s",paint_names[last]);
        else snprintf(buf,sizeof buf,"%d new paints in the garage",count);
    } else if (!success) {
        snprintf(buf,sizeof buf,"%s",G.outcome == WRECKED ?
                 "Brake into bends and keep off the shoulder." :
                 "Chain passes to refuel your boost.");
    } else {
        snprintf(buf,sizeof buf,"%s   /   %s",mode_names[G.mode],level_names[G.profile.level]);
    }
    text(500,394,14,buf,ICE,CENTER|BOLD);
    buttons(460);
}

static void hud_box(float x, float y, float w, float h)
{
    slash(x,y,w,h,13,DEEP,opt(OPT_CONTRAST)?1:.86f);
}

static void route(float spread)
{
    char buf[80];
    const char *name = district_names[district_at(G.distance)];
    float x = 20-spread;
    hud_box(x,18,299,75);
    if (G.mode == TOUR)
        snprintf(buf,sizeof buf,"%02d / 04   %s",G.leg+1,name);
    else snprintf(buf,sizeof buf,"Gate %02d   %s",G.leg+1,name);
    text(x+27,32,14,buf,PAPER,BOLD);
    snprintf(buf,sizeof buf,"%.2f KM",G.distance/1000.);
    text(x+23,61,14,buf,ICE,BOLD);
    float progress = (float)fmod(G.distance,LEG_METERS) / LEG_METERS;
    plate(x+145,64,115,7,0x374865,1);
    plate(x+145,64,115*progress,7,ICE,1);
    plate(x+259,61,3,13,PAPER,1);

    bool clock = gate_seconds() > 0;
    hud_box(394,18,212,75);
    text(500,30,13,clock?"Time left":"Elapsed",PAPER,CENTER|BOLD);
    if (clock) {
        int ticks = G.remaining;
        snprintf(buf,sizeof buf,"%02d.%02d",ticks/TICK_HZ,ticks%TICK_HZ*100/TICK_HZ);
        text(500,53,26,buf,ticks<5*TICK_HZ ? CORAL : GOLD,CENTER|BOLD|ITALIC);
    } else {
        format_time(G.ticks,buf,sizeof buf);
        text(500,54,21,buf,GOLD,CENTER|BOLD);
    }
    x = 750+spread;
    hud_box(x,18,230,75);
    text(x+33,32,14,"Score",MUTED,BOLD);
    snprintf(buf,sizeof buf,"%06d",G.score);
    text(x+201,55,22,buf,PAPER,RIGHT|BOLD|ITALIC);
    if (G.chain >= 2) {
        snprintf(buf,sizeof buf,"X %d",G.chain<5?G.chain:5);
        text(x+201,31,13,buf,GOLD,RIGHT|BOLD);
        plate(x+20,84,G.chainTicks*.59f,3,GOLD,1);
    }
}

static void speedometer(float y, float size, float spread)
{
    int speed = (int)roundf(G.car.speed * (opt(OPT_UNITS) ? 2.236936f : 3.6f));
    char buf[32];
    float x = 18-spread;
    y -= 92*size;
    hud_box(x,y,242*size,92*size);
    snprintf(buf,sizeof buf,"%d",speed);
    text(x+140*size,y+33*size,42*size,buf,PAPER,RIGHT|BOLD|ITALIC);
    text(x+161*size,y+58*size,14*size,opt(OPT_UNITS)?"MPH":"KM/H",ICE,BOLD);
    for (int i=0; i<17; ++i) {
        Color c = i<12?ICE:i<15?GOLD:CORAL;
        stripe(x+(30+i*11.3f)*size,y+15*size,10*size,9*size,G.car.speed>i*4.35f?c:0x34415b);
    }
}

static void meter(float x, float y, float size, const char *name, float amount, Color fill)
{
    char buf[16];
    snprintf(buf,sizeof buf,"%d",(int)ceilf(amount));
    text(x,y,14*size,name,PAPER,BOLD);
    text(x+214*size,y,14*size,buf,fill,RIGHT|BOLD);
    for (int i=0; i<12; ++i) {
        float a = clampf(amount*.12f - i,0,1);
        stripe(x+(i*18-3)*size,y+18*size,17*size,10*size,0x414760);
        if (a > .04f) stripe(x+(i*18-3)*size,y+18*size,(2+15*a)*size,10*size,fill);
    }
}

static void meters(float bottom, float size, float spread)
{
    float x = 982 + spread - 266*size, y = bottom - 103*size;
    hud_box(x,y,266*size,103*size);
    meter(x+31*size,y+17*size,size,"Boost",G.car.boost,ICE);
    meter(x+24*size,y+59*size,size,"Hull",G.car.health,G.car.health<=30?CORAL:GOLD);
}

static void toast(float x, float y, float h, const char *message, Color c)
{
    float w = text_width(message,h)+48;
    hud_box(x-w*.5f,y,w,h+24);
    text(x,y+12,h,message,c,CENTER|BOLD);
}

static void guidance(float spread)
{
    char buf[64];
    const Car *c = &G.car;
    Color c1 = PAPER;
    const char *hint = NULL;
    if (G.notice == HIT) {
        snprintf(buf,sizeof buf,"Hull -%d",G.reward);
        hint = buf;
        c1 = CORAL;
    } else if (G.notice == GATE) {
        snprintf(buf,sizeof buf,G.reward ? "Gate +%d S   /   Repaired" : "Gate   /   Repaired",G.reward);
        hint = buf;
        c1 = ICE;
    } else if (c->shoulder) {
        hint = c->x < 0 ? "Road  >>" : "<<  Road";
        c1 = GOLD;
    } else if (c->airborne) {
        snprintf(buf,sizeof buf,"Air  %.1f S",c->airTime);
        hint = buf;
        c1 = ICE;
    } else if (G.notice == PASS || G.notice == CLOSE_PASS || G.notice == LANDING) {
        const char *name = G.notice == PASS ? "Pass" : G.notice == CLOSE_PASS ? "Close" : "Landing";
        snprintf(buf,sizeof buf,"%s +%d",name,G.reward);
        hint = buf;
        c1 = G.notice == PASS ? PAPER : GOLD;
    }
    if (hint) toast(500,105,16,hint,c1);
    if (!opt(OPT_HINTS)) return;
    if (G.distance < 240) toast(865+spread,105,14,"Esc   Menu",PAPER);
    if ((G.distance < 78 && !c->throttle) || (c->speed < 1.f && !c->throttle)) {
        toast(157-spread,105,15,"W / Up   Accelerate",PAPER);
    } else if (G.distance < 78 && !c->boosting) {
        toast(133-spread,105,15,"Space   Boost",ICE);
    } else if (!c->airborne) {
        Ramp r = road_ramp(G.distance);
        if (r.z - G.distance < 132) {
            static const char *const lanes[] = {"< Left", "Centre", "Right >"};
            snprintf(buf,sizeof buf,"Jump   %s", lanes[r.lane+1]);
            toast(132-spread,105,15,buf,GOLD);
        } else {
            float bend = road_at(G.distance+G.car.speed*1.22f).bend;
            if (fabsf(bend) > .004f && G.car.speed > 41)
                toast(111-spread,105,15,bend > 0 ? "Bend  >>" : "<<  Bend",GOLD);
        }
    }
}

static void hud(void)
{
    oy = fminf(oy,10*u);
    /* Give the outer lanes room on wide screens. Keep the gauges in
     * peripheral view even in a very wide, short pane. */
    float spread = clampf(ox/u-55,0,155);
    route(spread);
    float bottom = (V.h-2*oy)/u - 21;
    float size = opt(OPT_HUD) ? 1.27f : 1;
    speedometer(bottom,size,spread);
    meters(bottom,size,spread);
    guidance(spread);
}

/* Small split panes retain a legible, cancel-first way out. Never let a
 * resized window hide a running clock or a confirmation dialog. */
static void small_pane(void)
{
    bool quit = G.menu.page == CONFIRM && G.menu.action == QUIT;
    float x = V.w*.5f, y = V.h*.5f;
    float size = fminf(16, fminf(V.w/22.f, V.h/10.f));
    rect(0,0,V.w,V.h,DEEP,1);
    rect(0,0,V.w,3,GOLD,1);
    label(x,y-4*size,1.7f*size,quit ? "Quit game?" :
          G.phase == DRIVING ? "Paused" : "Pleb Driver",PAPER,CENTER|BOLD|ITALIC);
    if (quit) {
        label(x,y-size,size,G.menu.row ? "Cancel     > Quit" : "> Cancel     Quit",
              GOLD,CENTER|BOLD);
        label(x,y+2*size,size,"A D  Move    Enter  Select",PAPER,CENTER);
    } else {
        label(x,y-size,size,"Enlarge terminal",ICE,CENTER|BOLD);
        label(x,y+size*.6f,size,"500 x 310 pixels minimum",PAPER,CENTER);
        label(x,y+2.7f*size,size,"Q  Quit",GOLD,CENTER);
    }
}

void interface(void)
{
    if (!game_fits()) { small_pane(); return; }
    u = fminf(V.w/1000.f,V.h/620.f);
    ox = (V.w - 1000*u)*.5f;
    oy = (V.h - 620*u)*.5f;
    if (G.menu.page == HOME || (G.menu.page == GARAGE && !G.menu.tab))
        ox = fminf(ox,110*u);
    switch (G.menu.page) {
    case HOME: main_menu(); break;
    case PAUSE: pause_menu(); break;
    case GARAGE:
        if (G.menu.tab) records();
        else garage();
        break;
    case GUIDE: guide(); break;
    case SETTINGS: settings_menu(); break;
    case SUMMARY: summary(); break;
    case CONFIRM: confirm_menu(); break;
    case DRIVE:
        if (G.phase == FINISHING) {
            const char *s = G.outcome == COMPLETED ? "Finish!" :
                            G.outcome == WRECKED ? "Wrecked" : "Time up";
            toast(500,143,34,s,G.outcome==COMPLETED ? GOLD : CORAL);
        } else hud();
        break;
    }
    if (G.menu.page != DRIVE) footer();
    if (G.muteTicks > 0) toast(500,161,13,opt(OPT_MUTE)?"Sound off":"Sound on",PAPER);
}
