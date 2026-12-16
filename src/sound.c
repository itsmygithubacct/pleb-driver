/* Optional banked audio: four continuously controlled layers plus one-shots. */
#include "pleb_driver.h"
#include "kilix_game_audio.h"
#include "tune.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const sample_names[PD_SOUND_COUNT] = {
    [PD_SOUND_ENGINE_IDLE] = "engine_idle.wav",
    [PD_SOUND_ENGINE_POWER] = "engine_power.wav",
    [PD_SOUND_TIRE_ROLL] = "tire_roll.wav",
    [PD_SOUND_NITRO_LOOP] = "nitro_loop.wav",
    [PD_SOUND_BOOST] = "boost.wav",
    [PD_SOUND_JUMP_TAKEOFF] = "jump_takeoff.wav",
    [PD_SOUND_JUMP_LANDING] = "jump_landing.wav",
    [PD_SOUND_TRAFFIC_IMPACT] = "traffic_impact.wav",
    [PD_SOUND_CRASH] = "crash.wav",
};

static pcmmix_bank sound_bank;
static pcmmix mixer;
static bool mixer_started, realtime;
static bool enabled;
static int loop_handles[4];
static float rpm;
static int gear;

static bool load_one(const char *root, Sound id, bool report)
{
    char path[4224], error[256];
    int n = snprintf(path,sizeof path,"%s/sfx/%s",root,sample_names[id]);
    if (n<0 || (size_t)n>=sizeof path) return false;
    if (pcmmix_bank_load_wav(&sound_bank,id,0,path,1,1,error,sizeof error)) return true;
    if (report) fprintf(stderr,"Invalid or missing %s (%s)\n",sample_names[id],error);
    return false;
}

bool pd_sound_init(bool offline)
{
    char stock[4096];
    const char *override = getenv("PLEB_DRIVER_ASSETS");
    if (mixer_started) return true;
    realtime = !offline;
    if (!kilix_game_data_root_from_executable(NULL,"assets","../share/pleb-driver/assets",
                                              stock,sizeof stock)) return false;
    bool custom = override && *override;
    if (!pcmmix_bank_init(&sound_bank,SFX_COUNT,0x50445256u)) return false;
    bool loaded = tune_init(&sound_bank);
    for (int i=0; i<PD_SOUND_COUNT; ++i) {
        if (load_one(custom ? override : stock,(Sound)i,offline)) continue;
        /* Validation is strict. Interactive play can fall back per slot. */
        if (offline || !custom || !load_one(stock,(Sound)i,false)) loaded = false;
    }
    pcmmix_options options;
    pcmmix_options_init(&options);
    options.max_voices = 20;
    options.offline = offline;
    if (!pcmmix_start(&mixer,&options)) return false;
    mixer_started = true;
    enabled = !opt(OPT_MUTE) && G.focused;
    pcmmix_set_enabled(&mixer,enabled);
    pcmmix_set_generator(&mixer,tune_generate,NULL);
    return loaded;
}

void pd_sound_shutdown(void)
{
    if (mixer_started) pcmmix_stop(&mixer);
    mixer_started = false;
    realtime = false;
    memset(loop_handles,0,sizeof loop_handles);
    pcmmix_bank_clear(&sound_bank);
    rpm = 0;
    gear = 0;
}

bool pd_sound_unavailable(void)
{
    return realtime && (!mixer_started || !pcmmix_is_running(&mixer));
}

void pd_sound_play(Sound id, float volume, float pitch)
{
    if (!mixer_started || id < 0 || id >= SFX_COUNT || !opt(OPT_EFFECTS) ||
        opt(OPT_MUTE) || !G.focused) return;
    pcmmix_bank_play(&mixer,&sound_bank,id,volume*opt(OPT_EFFECTS)/8.f,pitch);
}

static void layer(Sound id, float volume, float pitch)
{
    int *handle = &loop_handles[id];
    if (*handle>0 && pcmmix_voice_set(&mixer,*handle,volume,pitch)) return;
    if (volume>0) *handle = pcmmix_bank_loop(&mixer,&sound_bank,id,volume,pitch);
}

void pd_sound_update(void)
{
    if (!mixer_started) return;
    bool live = !opt(OPT_MUTE) && G.focused;
    if (live != enabled) {
        pcmmix_set_enabled(&mixer,live);
        enabled = live;
    }
    if (!enabled) return;
    bool driving = running();
    float motor = driving ? opt(OPT_ENGINE)/8.f : 0;
    float fx = driving ? opt(OPT_EFFECTS)/8.f : 0;
    const Car *c = &G.car;
    float speed = clampf(c->speed/60,0,1.12f);
    /* Hysteresis keeps the revs steady near an automatic shift. */
    static const float gears[] = {0,15,27,40,53,76};
    if (G.phase == IDLE) gear = 0;
    if (gear < 4 && c->speed > gears[gear+1]) ++gear;
    if (gear > 0 && c->speed < gears[gear]-3) --gear;
    float ratio = (c->speed-gears[gear])/(gears[gear+1]-gears[gear]);
    float target = .72f + .088f*gear + .36f*clampf(ratio,0,1) +
                   (c->throttle?.08f:0) + (c->airborne?.085f:0);
    rpm += (target-rpm)*.16f;
    layer(PD_SOUND_ENGINE_IDLE,motor*(.15f-.09f*speed),.86f+speed*.22f);
    layer(PD_SOUND_ENGINE_POWER,motor*(.03f+.16f*speed+(c->throttle?.072f:0)),
          fmaxf(.65f,rpm));
    float slip = c->shoulder ? .15f : fabsf(c->steer)*.05f;
    layer(PD_SOUND_TIRE_ROLL,c->airborne ? 0 : fx*speed*(.21f+slip),
          (c->shoulder?.51f:.72f)+speed*.49f);
    layer(PD_SOUND_NITRO_LOOP,c->boosting?fx*.24f:0,.92f+speed*.17f);
    bool audition = G.menu.page == SETTINGS && menu_setting(G.menu.row) == OPT_MUSIC;
    bool quiet = G.phase == DRIVING && !driving && !audition;
    tune_volume(quiet ? 0u : (unsigned)opt(OPT_MUSIC),driving);
}

bool pd_sound_check(void)
{
    game_init(1000,640,TOUR_SEED);
    bool ok = pd_sound_init(true);
    if (!ok) {
        pd_sound_shutdown();
        return false;
    }
    int16_t pcm[735];
    int peak = 0, count = 0;
    for (int id=0; id<SFX_COUNT; ++id) {
        pcmmix_set_enabled(&mixer,false);
        pcmmix_set_enabled(&mixer,true);
        pd_sound_play((Sound)id,.85f,1);
        bool signal = false;
        for (int tick=0; tick<18; ++tick) {
            pcmmix_mix_block(&mixer,pcm,ARRAY_COUNT(pcm));
            for (int i=0; i<ARRAY_COUNT(pcm); ++i)
                if (abs(pcm[i]) > 8) signal = true;
        }
        if (signal) ++count;
        else fprintf(stderr,"Silent cue %d\n",id);
    }
    game_start(TOUR,TOUR_SEED);
    for (int i=0; i<960; ++i) {
        game_autopilot();
        game_tick();
        pcmmix_mix_block(&mixer,pcm,ARRAY_COUNT(pcm));
        for (int j=0; j<ARRAY_COUNT(pcm); ++j)
            if (abs(pcm[j])>peak) peak=abs(pcm[j]);
    }
    game_key('m');
    game_tick();
    pcmmix_mix_block(&mixer,pcm,ARRAY_COUNT(pcm));
    for (int i=0; i<ARRAY_COUNT(pcm); ++i) if (pcm[i] != 0) ok = false;
    ok = ok && count==SFX_COUNT && peak>100 && peak<32767;
    printf("%s: mixer %d/%d active cues, 16 s drive peak %d, mute checked\n",
           ok?"PASS":"FAIL",count,SFX_COUNT,peak);
    pd_sound_shutdown();
    return ok;
}
