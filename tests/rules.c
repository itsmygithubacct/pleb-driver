/* Regression tests use only the public controls and fixed-step simulation
 * except where explicitly setting up a collision, ramp or checkpoint. */
#include "pleb_driver.h"
#include "draw.h"
#include "kilix_state.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#expr); exit(1); \
} } while(0)

static void tick(int n)
{
    for (int i=0; i<n; ++i) game_tick();
}

static void start(void)
{
    game_init(1000,640,23);
    game_start(TOUR,TOUR_SEED);
    CHECK(G.profile.level == SPORT && G.mode == TOUR && running());
}

static void test_road(void)
{
    for (unsigned seed=1; seed<=10; ++seed) {
        road_init(road_hash(seed));
        for (int i=-20; i<12000; ++i) {
            Road a = road_at(i), b = road_at(i+1);
            CHECK(fabsf(a.x-b.x)<.6f && fabsf(a.y-b.y)<.12f);
            CHECK(fabsf(a.heading-b.heading)<.009f);
            CHECK(fabsf(a.slope-b.slope)<.002f);
            CHECK(a.half>5.49f && a.half<6.41f);
            CHECK(fabsf(b.x-a.x-a.heading)<.005f);
        }
    }
    for (int i=0; i<DISTRICTS; ++i) {
        CHECK((int)district_at(i*LEG_METERS)==i);
        CHECK((int)district_at((i+1)*LEG_METERS-.01)==i);
        Ramp first = road_ramp(i*LEG_METERS);
        Ramp last = road_ramp(first.z+.01);
        CHECK(last.z-first.z > 600 && last.z < (i+1)*LEG_METERS);
        CHECK(first.lane>=-1 && first.lane<=1);
    }
    puts("PASS road continuity, lane widths, grade and ramps");
}

static void test_driving(void)
{
    start();
    G.held.accel = true;
    tick(90);
    float normal = G.car.speed;
    CHECK(normal > 25 && normal < 40);
    start();
    G.held = (Controls){.accel=true,.boost=true};
    tick(90);
    CHECK(G.car.speed>normal+20 && G.car.boost<65 && G.car.boosting);
    G.held.brake = true;
    tick(12);
    CHECK(!G.car.boosting && G.car.braking && !G.car.throttle);
    G.held = (Controls){.brake=true};
    tick(180);
    CHECK(G.car.speed==0 && G.car.health==100);
    G.profile.option[OPT_THROTTLE] = 1;
    tick(30);
    CHECK(G.car.speed==0);
    G.held.brake = false;
    tick(60);
    CHECK(G.car.speed>6);

    start();
    G.held = (Controls){.right=true,.accel=true};
    tick(35);
    CHECK(G.car.x>2.5f && G.car.x<5);
    tick(37);
    CHECK(G.car.shoulder && G.car.health<100);
    G.held = (Controls){.left=true,.accel=true};
    tick(36);
    CHECK(!G.car.shoulder && G.car.health>90 && G.car.x>0);

    start();
    G.car.speed=52;
    G.distance=459.75;
    game_tick();
    CHECK(G.car.airborne && G.car.lift>0);
    tick(23);
    CHECK(G.car.lift>2);
    tick(60);
    CHECK(!G.car.airborne && G.car.lift==0 && G.jumps==1);
    start();
    G.car.speed=18;
    G.distance=459.99;
    game_tick();
    CHECK(!G.car.airborne);
    start();
    G.car.x=3.93f;
    G.car.speed=52;
    G.distance=459.75;
    game_tick();
    CHECK(!G.car.airborne);
    puts("PASS pedals, steering, boost, shoulder recovery and jump envelope");
}

static void test_camera(void)
{
    /* The second launch in Palm Bay crests a hill at full boost.
     * Check the road itself, as it drops below the horizon here. */
    start();
    CHECK(render_init(640,400));
    while (G.distance < 1120 && running()) {
        game_autopilot();
        game_tick();
    }
    CHECK(G.car.airborne);
    while (G.car.vy > 0 && running()) {
        game_autopilot();
        game_tick();
    }
    CHECK(G.car.lift > 3.8f);
    for (int view=0; view<2; ++view) {
        for (int calm=0; calm<2; ++calm) {
            G.profile.option[OPT_VIEW] = view;
            G.profile.option[OPT_MOTION] = calm;
            render_frame();
            CHECK(render_fb());
            Pixel roof = project(at(sample_road(G.distance),G.car.x,G.car.lift+1.44f));
            Pixel lane = project(sample_road(G.distance+45).p);
            CHECK(roof.y > lane.y + .01f*V.h && roof.y < .65f*V.h);
        }
    }
    render_shutdown();
    puts("PASS landing visibility at full boost, both views and reduced motion");
}

static void test_traffic(void)
{
    start();
    float before = G.traffic[0].z;
    G.held.brake=true;
    tick(100);
    CHECK(G.distance+G.traffic[0].z>before+20);
    start();
    G.traffic[0]=(Traffic){.active=true,.type=COUPE,.z=3.6f,.speed=18,.cruise=18};
    G.car.speed=42;
    G.chain=5;
    game_tick();
    CHECK(G.traffic[0].hit && G.car.grace>0 && G.chain==0 && G.car.speed<30);
    float health=G.car.health;
    tick(60);
    CHECK(health<100 && G.car.health==health && G.passes==0);
    CHECK(!G.traffic[0].active || !G.traffic[0].hit);
    for (int v=COUPE; v<=TRUCK; ++v) {
        start();
        G.car.speed=54;
        G.car.airborne=true;
        G.car.lift=1.8f;
        G.traffic[0]=(Traffic){.active=true,.type=(Vehicle)v,.z=1,.speed=18,.cruise=18};
        game_tick();
        CHECK(G.traffic[0].hit == (v!=COUPE));
    }
    start();
    G.car.speed=55;
    G.car.boost=20;
    G.car.x=2.21f;
    G.traffic[0]=(Traffic){.active=true,.type=COUPE,.z=-3.75f,.speed=17,.cruise=17};
    game_tick();
    CHECK(G.passes==1 && G.nearPasses==1 && G.chain==1);
    CHECK(G.car.boost>=34 && G.car.health==100);
    int score=G.score;
    G.held.brake=true;
    tick(320);
    CHECK(G.passes==1 && !G.chain && G.score>=score);

    for (unsigned seed=1; seed<=24; ++seed) {
        game_init(1000,640,seed);
        G.profile.level = (Level)(seed%3);
        game_start(ENDLESS,road_hash(seed));
        for (int j=0; j<7200; ++j) {
            if (!(j%6)) game_autopilot();
            game_tick();
            for (int i=0; i<MAX_TRAFFIC; ++i) {
                const Traffic *a = &G.traffic[i];
                if (!a->active) continue;
                CHECK(abs(a->lane)<=1 && a->speed>=16 && a->speed<=25);
                for (int k=0; k<i; ++k) {
                    const Traffic *b = &G.traffic[k];
                    if (!b->active) continue;
                    if (a->group==b->group) CHECK(a->lane!=b->lane);
                    else CHECK(fabsf(a->z-b->z)>43);
                }
            }
            if (G.phase!=DRIVING) break;
        }
    }
    puts("PASS moving traffic, contact grace, close calls, open lane and pack spacing");
}

static void test_progress(void)
{
    start();
    G.distance=1499.95;
    G.remaining=1;
    G.car.health=23;
    G.car.boost=19;
    game_tick();
    CHECK(G.leg==1 && G.remaining==gate_seconds()*TICK_HZ);
    CHECK(G.car.health==43 && G.car.boost>=49 && G.notice==GATE);
    CHECK(paint_open(2) && G.profile.records[TOUR][SPORT].meters>=1500);
    G.held.brake=true;
    tick(G.remaining);
    CHECK(G.outcome==TIMED_OUT && !G.profile.finishes);
    tick(60);
    CHECK(G.menu.page==SUMMARY);
    game_key(KEY_ENTER);
    CHECK(G.distance==0 && G.leg==0 && G.car.health==100 && G.seed==TOUR_SEED);
    G.car.health=1;
    G.traffic[0]=(Traffic){.active=true,.type=TRUCK,.z=3,.speed=16,.cruise=16};
    game_tick();
    CHECK(G.outcome==WRECKED && !G.car.health);
    tick(60);
    game_key(KEY_ESC);
    CHECK(G.menu.page==HOME && !G.quit);
    game_key(KEY_LEFT); game_key(KEY_ENTER);
    G.held.brake=true;
    tick(3600);
    CHECK(G.profile.level==CRUISE && !gate_seconds() && running());
    CHECK(!paint_open(4) && !paint_open(6));
    puts("PASS last-tick checkpoint, repair, timeout, wreck, retry and untimed Cruise");
}

static int race(int level, bool access, int *time)
{
    game_init(1000,640,42);
    G.profile.level=(Level)level;
    if (access) {
        G.profile.option[OPT_MUTE]=G.profile.option[OPT_FPS]=1;
        G.profile.option[OPT_VIEW]=G.profile.option[OPT_MOTION]=1;
        G.profile.option[OPT_CONTRAST]=G.profile.option[OPT_HUD]=1;
        G.profile.option[OPT_UNITS]=1;
    }
    game_start(TOUR,TOUR_SEED);
    for (int i=0; i<10000 && running(); ++i) {
        game_autopilot();
        game_tick();
    }
    CHECK(G.outcome==COMPLETED && G.distance==TOUR_METERS);
    CHECK(G.car.health>0 && G.passes>15 && G.jumps>=1 && G.bestChain>=8);
    CHECK(paint_open(2) && paint_open(3) && paint_open(4));
    CHECK(paint_open(6) == (level!=CRUISE && medal(G.ticks)==3));
    CHECK(G.profile.records[TOUR][level].time==G.ticks);
    CHECK(G.profile.finishes==1);
    *time=G.ticks;
    return G.score;
}

static void test_tour(void)
{
    for (int l=0; l<LEVELS; ++l) {
        int a,b;
        int normal=race(l,false,&a);
        int changed=race(l,true,&b);
        CHECK(a==b && normal==changed);
        printf("PASS %s tour: %.2fs, %d points, %d passes, %d jumps, settings parity\n",
               level_names[l],a/(double)TICK_HZ,normal,G.passes,G.jumps);
    }
}

static void test_menus(void)
{
    game_init(800,500,42);
    game_key(KEY_ESC);
    CHECK(G.menu.page==HOME && !G.quit);
    game_key('s');
    game_key(KEY_ENTER);
    CHECK(running() && G.mode==ENDLESS);
    uint32_t seed=G.seed;
    Traffic opening[MAX_TRAFFIC];
    memcpy(opening,G.traffic,sizeof opening);
    tick(90);
    game_key('p');
    game_key('s');
    game_key(KEY_ENTER);
    CHECK(G.menu.page==CONFIRM && G.menu.action==RESTART && !G.menu.row);
    game_key(KEY_ENTER);
    CHECK(G.menu.page==PAUSE && G.ticks==90);
    game_key(KEY_ENTER); game_key('d'); game_key(KEY_ENTER);
    CHECK(running() && !G.ticks && G.seed==seed);
    CHECK(!memcmp(opening,G.traffic,sizeof opening));
    CHECK(G.profile.records[ENDLESS][SPORT].meters>0);
    game_key(KEY_ESC);
    game_key('s'); game_key('s'); game_key(KEY_ENTER);
    CHECK(G.menu.page==GUIDE);
    game_key(KEY_ESC); game_key('s'); game_key(KEY_ENTER);
    CHECK(G.menu.page==SETTINGS && !G.menu.tab);
    game_key(KEY_DOWN); game_key(KEY_RIGHT);
    CHECK(opt(OPT_THROTTLE));
    game_key(KEY_TAB); game_key(KEY_DOWN); game_key(KEY_ENTER);
    CHECK(opt(OPT_HUD));
    game_key(KEY_TAB); game_key('s'); game_key('s');
    for (int i=0; i<12; ++i) game_key('a');
    CHECK(!opt(OPT_ENGINE));
    for (int i=0; i<12; ++i) game_key('d');
    CHECK(opt(OPT_ENGINE)==10);
    game_key(KEY_ESC);
    CHECK(G.menu.page==PAUSE && G.menu.row==3 && !G.ticks);
    game_key(KEY_ESC);
    tick(12);
    CHECK(running() && G.car.throttle);
    game_resize(240,160);
    game_key(KEY_ESC); game_key(KEY_ENTER);
    tick(120);
    CHECK(!game_fits() && G.menu.page==PAUSE && G.ticks==12);
    game_resize(800,500);
    CHECK(game_fits() && G.menu.page==PAUSE);
    game_key('w'); game_key('w'); game_key(KEY_ENTER);
    CHECK(G.menu.page==CONFIRM && G.menu.action==ABANDON);
    game_key('d'); game_key(KEY_ENTER);
    CHECK(G.menu.page==HOME && G.menu.row==ENDLESS);
    game_key(KEY_ENTER);
    CHECK(G.seed!=seed && opt(OPT_THROTTLE));
    game_home();
    game_key('s'); game_key(KEY_ENTER);
    CHECK(G.menu.page==GARAGE && G.menu.row==0);
    game_key('s'); game_key(KEY_ENTER);
    CHECK(G.profile.paint==1);
    game_key('s'); game_key(KEY_ENTER);
    CHECK(G.profile.paint==1 && !paint_open(2));
    game_key(KEY_TAB);
    CHECK(G.menu.tab==1 && menu_count()==1);
    game_key(KEY_ESC); game_key(KEY_ESC);
    CHECK(G.menu.page==HOME && G.menu.row==2 && !G.quit);
    puts("PASS restart, route seed, guide, settings, resize, abandon, paints and records");
}

static void test_profile(void)
{
    /* Even a broken or ignored override must land in the test directory. */
    char path[4096];
    CHECK(getcwd(path,sizeof path));
    CHECK(strlen(path)+24<sizeof path);
    strcat(path,"/test-drive-XXXXXX");
    CHECK(mkdtemp(path));
    CHECK(setenv("XDG_DATA_HOME",path,1)==0);
    start();
    CHECK(setenv("PLEB_DRIVER_PROFILE","",1)==0);
    profile_open();
    CHECK(G.readOnly);
    profile_close();
    CHECK(setenv("PLEB_DRIVER_PROFILE","relative",1)==0);
    profile_open();
    CHECK(G.readOnly);
    profile_close();

    CHECK(setenv("PLEB_DRIVER_PROFILE",path,1)==0);
    char file[4300], dir[4200];
    snprintf(dir,sizeof dir,"%s/pleb-driver-tour",path);
    snprintf(file,sizeof file,"%s/profile-v1.state",dir);
    start();
    profile_open();
    CHECK(!G.readOnly);
    G.profile.option[OPT_MOTION]=1;
    G.profile.level=PRO;
    G.profile.records[TOUR][PRO]=(Record){.meters=6000,.score=43210,.time=6000};
    G.profile.paint=6;
    G.dirty=true;
    profile_close();
    struct stat st;
    CHECK(!stat(file,&st) && (st.st_mode & 0777)==0600);
    start();
    profile_open();
    CHECK(!G.readOnly && opt(OPT_MOTION) && G.profile.paint==6);
    CHECK(G.profile.records[TOUR][PRO].score==43210 && G.profile.level==PRO);

    FILE *out=fopen(file,"wb");
    CHECK(out && fputs("other writer",out)>0 && fclose(out)==0);
    G.dirty=true;
    profile_close();
    CHECK(G.readOnly && !stat(file,&st) && st.st_size==12);
    start();
    profile_open();
    CHECK(G.readOnly && !opt(OPT_MOTION));
    G.dirty=true;
    profile_close();
    CHECK(!stat(file,&st) && st.st_size==12);
    CHECK(!unlink(file));

    kilixstate_store store;
    kilixstate_options opts;
    kilixstate_options_init(&opts);
    opts.app_id="pleb-driver-tour";
    opts.filename="profile-v1.state";
    opts.base_directory=path;
    CHECK(kilixstate_store_init(&store,&opts)==KILIXSTATE_OK);
    CHECK(!flock(store.directory_fd,LOCK_EX|LOCK_NB));
    profile_open();
    CHECK(G.readOnly);
    profile_close();
    CHECK(!flock(store.directory_fd,LOCK_UN));
    unsigned char future[128]={2};
    CHECK(kilixstate_save(&store,future,sizeof future)==KILIXSTATE_OK);
    profile_open();
    CHECK(G.readOnly);
    G.dirty=true;
    profile_close();
    unsigned char bytes[128];
    size_t bytesRead;
    CHECK(kilixstate_load(&store,bytes,sizeof bytes,&bytesRead)==KILIXSTATE_OK);
    CHECK(bytesRead==sizeof bytes && memcmp(future,bytes,sizeof bytes)==0);
    kilixstate_store_close(&store);
    CHECK(!unlink(file));
    CHECK(!symlink("absent",file));
    profile_open();
    CHECK(G.readOnly);
    G.dirty=true;
    profile_close();
    CHECK(!lstat(file,&st) && S_ISLNK(st.st_mode));
    CHECK(!unlink(file) && !rmdir(dir) && !rmdir(path));
    puts("PASS isolated profile round-trip, conflicts, bad CRC, unknown version and symlinks");
}

int main(void)
{
    test_road();
    test_driving();
    test_camera();
    test_traffic();
    test_progress();
    test_tour();
    test_menus();
    test_profile();
    return 0;
}
