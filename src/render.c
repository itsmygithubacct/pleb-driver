#include "draw.h"

#include <stdlib.h>
#include <string.h>

View V;

bool render_init(int w, int h)
{
    render_shutdown();
    if (w <= 0 || h <= 0 || w > 4096 || h > 2160) return false;
    if (!sr_canvas_init(&V.canvas, w, h)) return false;
    V.depth = malloc((size_t)w * h * sizeof *V.depth);
    V.rgba = malloc((size_t)w * h * 4);
    if (!V.depth || !V.rgba) {
        render_shutdown();
        return false;
    }
    V.w = w;
    V.h = h;
    game_resize(w,h);
    return true;
}

uint8_t *render_fb(void)
{
    if (!V.rgba || !sr_pack_rgba(&V.canvas, V.rgba, (size_t)V.w * V.h * 4)) return NULL;
    return V.rgba;
}

void render_shutdown(void)
{
    sr_canvas_free(&V.canvas);
    free(V.depth);
    free(V.rgba);
    V = (View){0};
}

static void camera(void)
{
    bool reduced = opt(OPT_MOTION);
    bool high = opt(OPT_VIEW);
    V.showroom = G.phase == IDLE;
    V.time = (V.showroom ? G.uiTicks : G.ticks + G.endTicks) * TICK_DT;
    V.distance = V.showroom ? 248 : G.distance;
    V.origin = road_at(V.distance);
    V.grade = V.origin.slope * .83f;
    V.heading = V.origin.heading;
    float w = V.w, h = V.h;
    if (V.showroom) {
        float dolly = .24f * sinf(V.time * .35f);
        V.back = 6.45f + dolly;
        V.eye = 1.64f + .1f * sinf(V.time * .31f);
        V.lateral = 0;
        V.focal = fminf((.67f + .05f*clampf((w/h-.8f)/.7f,0,1)) * w, 1.12f * h);
        float unit = fminf(w/1000, h/620);
        float panel = 418*unit + fminf((w-1000*unit)*.5f,110*unit);
        V.cx = (w+panel)*.5f;
        V.cy = h * .46f;
        return;
    }

    /* Only the look-ahead drifts with the bend. The camera never lags
     * in Z, so the player stays the same size at every frame rate. */
    float shake = reduced ? 0 : G.shake;
    float load = reduced ? 0 : clampf((G.car.speed - 55) / 21.f, 0, 1);
    float peek = road_at(G.distance + 27).heading - V.origin.heading;
    /* Rise up the ramp before takeoff. Leave enough of the road visible
     * over the roof to choose a landing lane even at full boost. */
    float lift = G.car.airborne ? G.car.lift : ramp_lift(G.distance,G.car.x);
    float pullback = reduced ? 0 : lift*(high ? .21f : .38f);
    V.back = (high ? 12.3f : 9.65f) + .38f * load + pullback;
    V.focal = fminf(w * .85f, h * (high ? .99f : 1.04f)) * (1 - load * .038f);
    V.eye = (high ? 4.74f : 3.39f) + lift*(high ? .75f : .95f);
    V.lateral = G.car.x * (high ? .71f : .79f);
    V.cx = w * .5f - V.focal * peek * .27f + h * .012f * shake * sinf(G.ticks * 2.3f);
    /* In a tall split pane the width limits the focal length. Keep the
     * coupe near the lower third instead of filling the bottom with road. */
    float extra = fmaxf(0, h - .85f*w/(high ? .99f : 1.04f));
    V.cy = h * ((high ? .36f : .39f) - .034f*pullback) + .39f*extra +
           h * .008f * shake * cosf(G.ticks * 1.4f);
}

void render_frame(void)
{
    if (!V.rgba) return;
    if (!game_fits()) {
        interface();
        return;
    }
    camera();
    memset(V.depth, 0, (size_t)V.w * V.h * sizeof *V.depth);
    sky();
    draw_track();
    vehicles();
    effects();
    interface();
}
