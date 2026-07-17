#include "pleb_driver.h"
#include "soft_raster.h"
#include "scene3d.h"
#include "terrain3d.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *fb = NULL;
static sr_canvas canvas;
static float *zbuf = NULL;
static int W = 0, H = 0;
static Camera3D Cam;
static float ViewDist = 0.0f;
static Camera3D SmoothCam;
static bool SmoothCamValid = false;
static int SmoothCamState = -1;

uint8_t *render_fb(void)
{
    if (fb != NULL)
        (void)sr_pack_rgba(&canvas, fb, (size_t)W * (size_t)H * 4u);
    return fb;
}

void render_init(int w, int h)
{
    W = w;
    H = h;
    fb = malloc((size_t)W * H * 4);
    (void)sr_canvas_init(&canvas, W, H);
    zbuf = malloc((size_t)W * H * sizeof *zbuf);
}

void render_shutdown(void)
{
    free(fb);
    sr_canvas_free(&canvas);
    free(zbuf);
    fb = NULL;
    zbuf = NULL;
}

static inline uint32_t rgb3(int r, int g, int b)
{
    r = r < 0 ? 0 : (r > 255 ? 255 : r);
    g = g < 0 ? 0 : (g > 255 ? 255 : g);
    b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static uint32_t mix_rgb(uint32_t a, uint32_t b, float t)
{
    return sr_mix(a, b, t);
}

static uint32_t shade_rgb(uint32_t c, float s)
{
    return rgb3((int)(((c >> 16) & 255) * s),
                (int)(((c >> 8) & 255) * s),
                (int)((c & 255) * s));
}

static inline void set_px(int x, int y, uint32_t rgb)
{
    sr_px(&canvas, x, y, rgb);
}

static inline void set_px_depth(int x, int y, uint32_t rgb, float depth)
{
    if (x < 0 || x >= W || y < 0 || y >= H) return;
    size_t idx = (size_t)y * W + x;
    if (depth > zbuf[idx] + 0.35f) return;
    zbuf[idx] = depth;
    set_px(x, y, rgb);
}

static inline void blend_px(int x, int y, uint32_t rgb, float a)
{
    sr_blend(&canvas, x, y, rgb, a);
}

static inline void blend_px_depth(int x, int y, uint32_t rgb, float a, float depth)
{
    if (x < 0 || x >= W || y < 0 || y >= H || a <= 0.0f) return;
    size_t idx = (size_t)y * W + x;
    if (depth > zbuf[idx] + 0.55f) return;
    zbuf[idx] = fminf(zbuf[idx], depth);
    blend_px(x, y, rgb, a);
}

static void fill_rect(float fx, float fy, float fw, float fh, uint32_t rgb, float a)
{
    sr_fill_rect(&canvas, fx, fy, fw, fh, rgb, a);
}

static void fill_ellipse(float cx, float cy, float rx, float ry, uint32_t rgb, float a)
{
    sr_fill_ellipse(&canvas, cx, cy, rx, ry, rgb, a);
}

static void draw_line(float x0, float y0, float x1, float y1, float width,
                      uint32_t rgb, float a)
{
    sr_line(&canvas, x0, y0, x1, y1, width, rgb, a, 0, 0);
}

static void draw_line_depth(float x0, float y0, float x1, float y1, float width,
                            uint32_t rgb, float a, float depth)
{
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    if (len2 < 0.01f) {
        fill_ellipse(x0, y0, width * 0.5f, width * 0.5f, rgb, a);
        return;
    }
    float hw = width * 0.5f;
    int ix0 = (int)floorf(fminf(x0, x1) - hw - 1.0f);
    int ix1 = (int)ceilf(fmaxf(x0, x1) + hw + 1.0f);
    int iy0 = (int)floorf(fminf(y0, y1) - hw - 1.0f);
    int iy1 = (int)ceilf(fmaxf(y0, y1) + hw + 1.0f);
    for (int y = iy0; y <= iy1; y++) {
        for (int x = ix0; x <= ix1; x++) {
            float px = x + 0.5f - x0;
            float py = y + 0.5f - y0;
            float t = clampf((px * dx + py * dy) / len2, 0.0f, 1.0f);
            float qx = px - t * dx;
            float qy = py - t * dy;
            float cov = hw + 0.5f - sqrtf(qx * qx + qy * qy);
            if (cov > 0.0f)
                blend_px_depth(x, y, rgb, a * clampf(cov, 0.0f, 1.0f), depth);
        }
    }
}

static void fill_poly(const float *xs, const float *ys, int n, uint32_t rgb, float a)
{
    if (n < 3) return;
    float minY = ys[0], maxY = ys[0];
    for (int i = 1; i < n; i++) {
        if (ys[i] < minY) minY = ys[i];
        if (ys[i] > maxY) maxY = ys[i];
    }
    int y0 = (int)floorf(minY), y1 = (int)ceilf(maxY);
    for (int y = y0; y <= y1; y++) {
        float nodes[16];
        int count = 0;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            float yi = ys[i], yj = ys[j];
            if ((yi < y + 0.5f && yj >= y + 0.5f) ||
                (yj < y + 0.5f && yi >= y + 0.5f)) {
                if (count < 16) {
                    nodes[count++] = xs[i] + (y + 0.5f - yi) /
                        (yj - yi) * (xs[j] - xs[i]);
                }
            }
        }
        for (int i = 0; i < count - 1; i++) {
            for (int j = i + 1; j < count; j++) {
                if (nodes[j] < nodes[i]) {
                    float t = nodes[i]; nodes[i] = nodes[j]; nodes[j] = t;
                }
            }
        }
        for (int i = 0; i + 1 < count; i += 2) {
            int x0 = (int)floorf(nodes[i]);
            int x1 = (int)ceilf(nodes[i + 1]);
            for (int x = x0; x <= x1; x++)
                blend_px(x, y, rgb, a);
        }
    }
}

static void fill_poly_depth(const float *xs, const float *ys, const float *zs,
                            int n, uint32_t rgb, float a)
{
    if (n < 3) return;
    float depth = 0.0f;
    for (int i = 0; i < n; i++) depth += zs[i];
    depth /= n;

    float minY = ys[0], maxY = ys[0];
    for (int i = 1; i < n; i++) {
        if (ys[i] < minY) minY = ys[i];
        if (ys[i] > maxY) maxY = ys[i];
    }
    int y0 = (int)floorf(minY), y1 = (int)ceilf(maxY);
    for (int y = y0; y <= y1; y++) {
        float nodes[16];
        int count = 0;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            float yi = ys[i], yj = ys[j];
            if ((yi < y + 0.5f && yj >= y + 0.5f) ||
                (yj < y + 0.5f && yi >= y + 0.5f)) {
                if (count < 16)
                    nodes[count++] = xs[i] + (y + 0.5f - yi) /
                        (yj - yi) * (xs[j] - xs[i]);
            }
        }
        for (int i = 0; i < count - 1; i++) {
            for (int j = i + 1; j < count; j++) {
                if (nodes[j] < nodes[i]) {
                    float t = nodes[i]; nodes[i] = nodes[j]; nodes[j] = t;
                }
            }
        }
        for (int i = 0; i + 1 < count; i += 2) {
            int x0 = (int)floorf(nodes[i]);
            int x1 = (int)ceilf(nodes[i + 1]);
            for (int x = x0; x <= x1; x++)
                blend_px_depth(x, y, rgb, a, depth);
        }
    }
}

static int text_width(const char *s, int scale)
{
    return sr_text_width(s, scale);
}

static void draw_text_raw(int x, int y, const char *s, uint32_t rgb, float a, int scale)
{
    sr_text(&canvas, (float)x, (float)y, s, rgb, a, scale);
}

static void draw_text_shadow(int x, int y, const char *s,
                             uint32_t rgb, float a, int scale)
{
    draw_text_raw(x + scale, y + scale, s, 0x071018, 0.75f * a, scale);
    draw_text_raw(x, y, s, rgb, a, scale);
}

static void draw_text_center(int y, const char *s, uint32_t rgb, int scale)
{
    draw_text_shadow((W - text_width(s, scale)) / 2, y, s, rgb, 1.0f, scale);
}

static void clear_scene(void)
{
    if (zbuf) {
        for (int i = 0; i < W * H; i++)
            zbuf[i] = 1.0e9f;
    }
    for (int y = 0; y < H; y++) {
        float t = (float)y / (float)H;
        uint32_t c;
        if (t < 0.55f) {
            float u = t / 0.55f;
            c = rgb3((int)(86 + u * 40), (int)(151 + u * 55), (int)(206 + u * 32));
        } else {
            float u = (t - 0.55f) / 0.45f;
            c = rgb3((int)(38 + u * 28), (int)(93 + u * 34), (int)(62 + u * 12));
        }
        for (int x = 0; x < W; x++)
            set_px(x, y, c);
    }
}

static void draw_sky_details(int horizon)
{
    fill_ellipse(W * 0.78f, H * 0.15f, W * 0.035f, W * 0.035f, 0xffd166, 0.92f);
    fill_ellipse(W * 0.79f, H * 0.145f, W * 0.055f, W * 0.055f, 0xffe08a, 0.15f);

    float xs1[] = { -W * 0.10f, W * 0.18f, W * 0.46f };
    float ys1[] = { (float)horizon, H * 0.19f, (float)horizon };
    fill_poly(xs1, ys1, 3, 0x51636f, 0.56f);
    float xs2[] = { W * 0.22f, W * 0.50f, W * 0.82f };
    float ys2[] = { (float)horizon, H * 0.22f, (float)horizon };
    fill_poly(xs2, ys2, 3, 0x465764, 0.52f);
    float xs3[] = { W * 0.55f, W * 0.86f, W * 1.15f };
    float ys3[] = { (float)horizon, H * 0.17f, (float)horizon };
    fill_poly(xs3, ys3, 3, 0x5f6f74, 0.46f);
}

static float angle_delta(float from, float to)
{
    float d = to - from;
    while (d > 3.14159265f) d -= 6.28318531f;
    while (d < -3.14159265f) d += 6.28318531f;
    return d;
}

static uint32_t terrain_lit_color(float x, float z, float depth)
{
    uint32_t base = terrain3d_color(x, z);
    float h = terrain3d_height(x, z);
    float hx = terrain3d_height(x + 1.0f, z);
    float hz = terrain3d_height(x, z + 1.0f);
    Vec3 n = vec3_norm(vec3(-(hx - h), 1.0f, -(hz - h)));
    Vec3 light = vec3_norm(vec3(-0.45f, 0.86f, -0.24f));
    float d = clampf(vec3_dot(n, light), 0.0f, 1.0f);
    float shade = 0.48f + d * 0.58f;
    if (terrain3d_on_road(x, z, 0.0f))
        shade = 0.78f + d * 0.22f;
    base = shade_rgb(base, shade);
    return mix_rgb(base, 0x92c6dd, clampf((depth - 120.0f) / 430.0f, 0.0f, 0.72f));
}

static float road_yaw_at(float z)
{
    return atan2f(road_center(z + 6.0f) - road_center(z - 6.0f), 12.0f);
}

static Vec3 road_point(float z, float offset, float lift)
{
    float x = road_center(z) + offset;
    return vec3(x, terrain3d_height(x, z) + lift, z);
}

static void setup_camera(void)
{
    float dist = G.car.distance;
    if (G.state == GS_TITLE)
        dist += 165.0f;
    ViewDist = dist;
    float shakeX = sinf(G.frameCount * 9.73f) * G.cameraShake * 0.012f;
    float shakeY = cosf(G.frameCount * 11.17f) * G.cameraShake * 0.004f;
    float camZ = dist - 17.5f;
    float camX = road_center(camZ) + G.car.x * 0.65f + shakeX;
    float carX = road_center(dist) + G.car.x;
    float carGround = terrain3d_height(carX, dist);
    float targetZ = dist + 70.0f;
    float targetX = road_center(targetZ) + G.car.x * 0.55f;
    float roadYaw = atan2f(targetX - camX, targetZ - camZ);
    Vec3 pos = vec3(camX,
                    carGround + 6.35f + G.car.y * 0.35f + G.car.speed * 0.0035f,
                    camZ);
    Camera3D target = camera3d_make(W, H, pos, roadYaw + G.car.yaw * 0.055f,
                                    -0.060f + shakeY, G.car.roll * 0.018f,
                                    61.0f, H * 0.490f);
    if (!SmoothCamValid || SmoothCamState != G.state) {
        SmoothCam = target;
        SmoothCamValid = true;
        SmoothCamState = G.state;
    } else {
        SmoothCam.pos.x += (target.pos.x - SmoothCam.pos.x) * 0.085f;
        SmoothCam.pos.y += (target.pos.y - SmoothCam.pos.y) * 0.080f;
        SmoothCam.pos.z += (target.pos.z - SmoothCam.pos.z) * 0.105f;
        SmoothCam.yaw += angle_delta(SmoothCam.yaw, target.yaw) * 0.050f;
        SmoothCam.pitch += (target.pitch - SmoothCam.pitch) * 0.065f;
        SmoothCam.roll += (target.roll - SmoothCam.roll) * 0.060f;
        SmoothCam.cy += (target.cy - SmoothCam.cy) * 0.100f;
    }
    Cam = camera3d_make(W, H, SmoothCam.pos, SmoothCam.yaw, SmoothCam.pitch,
                        SmoothCam.roll, 61.0f, SmoothCam.cy);
}

static bool draw_world_poly(const Vec3 *pts, int n, uint32_t color, float alpha)
{
    if (n < 3 || n > 8) return false;
    float xs[8], ys[8], zs[8];
    ScreenPoint sp;
    for (int i = 0; i < n; i++) {
        if (!camera3d_project(&Cam, pts[i], &sp)) return false;
        xs[i] = sp.x;
        ys[i] = sp.y;
        zs[i] = sp.depth;
    }
    fill_poly_depth(xs, ys, zs, n, color, alpha);
    return true;
}

static void draw_world_line(Vec3 a, Vec3 b, float width, uint32_t color, float alpha)
{
    ScreenPoint pa, pb;
    if (!camera3d_project(&Cam, a, &pa) || !camera3d_project(&Cam, b, &pb)) return;
    draw_line_depth(pa.x, pa.y, pb.x, pb.y,
                    fmaxf(1.0f, width * (pa.scale + pb.scale) * 0.5f),
                    color, alpha, (pa.depth + pb.depth) * 0.5f);
}

static void draw_projected_road(void)
{
    int horizon = (int)(H * 0.34f);
    draw_sky_details(horizon);

    int *top = malloc((size_t)W * sizeof *top);
    if (!top) return;
    for (int x = 0; x < W; x++) top[x] = H;

    float cy = cosf(Cam.yaw);
    float sy = sinf(Cam.yaw);
    const int slices = 285;
    const float nearD = 3.0f;
    const float farD = 560.0f;
    for (int slice = 0; slice < slices; slice++) {
        float t = (slice + 0.5f) / slices;
        float depth = nearD + t * t * (farD - nearD);
        for (int sx = 0; sx < W; sx++) {
            float localX = (sx - Cam.cx) * depth / Cam.focal;
            float worldX = Cam.pos.x + localX * cy + depth * sy;
            float worldZ = Cam.pos.z - localX * sy + depth * cy;
            float h = terrain3d_height(worldX, worldZ);

            ScreenPoint sp;
            if (!camera3d_project(&Cam, vec3(worldX, h, worldZ), &sp)) continue;
            int y = (int)floorf(sp.y);
            if (y >= top[sx]) continue;
            if (y < horizon) y = horizon;

            uint32_t c = terrain_lit_color(worldX, worldZ, depth);
            for (int py = y; py < top[sx] && py < H; py++)
                set_px_depth(sx, py, c, depth);
            top[sx] = y;
        }
    }
    free(top);

    for (float z = ViewDist + 16.0f; z < ViewDist + 520.0f; z += 44.0f) {
        float h = road_half_width(z) + 2.6f;
        Vec3 l0 = road_point(z, -h, 0.0f);
        Vec3 l1 = vec3(l0.x, l0.y + 1.15f, l0.z);
        Vec3 r0 = road_point(z, h, 0.0f);
        Vec3 r1 = vec3(r0.x, r0.y + 1.15f, r0.z);
        draw_world_line(l0, l1, 0.055f, 0xdce8dd, 0.65f);
        draw_world_line(r0, r1, 0.055f, 0xdce8dd, 0.65f);
    }
}

static void draw_box3d(Box3D box, uint32_t color, float alpha)
{
    static const int faces[6][4] = {
        { 0, 1, 2, 3 }, { 4, 7, 6, 5 }, { 0, 4, 5, 1 },
        { 3, 2, 6, 7 }, { 0, 3, 7, 4 }, { 1, 5, 6, 2 }
    };
    Vec3 verts[8];
    scene3d_box_vertices(&box, verts);

    struct FaceDraw { int i; float depth; } order[6];
    for (int i = 0; i < 6; i++) {
        order[i].i = i;
        order[i].depth = scene3d_face_depth(&Cam, verts, faces[i], 4);
    }
    for (int i = 0; i < 5; i++) {
        for (int j = i + 1; j < 6; j++) {
            if (order[j].depth > order[i].depth) {
                struct FaceDraw t = order[i]; order[i] = order[j]; order[j] = t;
            }
        }
    }

    Vec3 light = vec3(-0.35f, 0.82f, -0.28f);
    for (int oi = 0; oi < 6; oi++) {
        int fi = order[oi].i;
        Vec3 pts[4] = {
            verts[faces[fi][0]], verts[faces[fi][1]],
            verts[faces[fi][2]], verts[faces[fi][3]]
        };
        float shade = scene3d_face_light(verts, faces[fi], 4, light);
        draw_world_poly(pts, 4, shade_rgb(color, shade), alpha);
    }
}

static Vec3 car_local_point(float x, float y, float z, Vec3 origin, float yaw, float pitch, float roll)
{
    return vec3_add(origin, scene3d_rotate(vec3(x, y, z), yaw, pitch, roll));
}

static void draw_vehicle_model(Vec3 base, float yaw, float pitch, float roll,
                               uint32_t body, bool player, int type)
{
    float length = type == TRAFFIC_TRUCK ? 3.9f : 3.15f;
    float width = type == TRAFFIC_TRUCK ? 1.65f : 1.42f;
    float bodyH = type == TRAFFIC_TRUCK ? 1.15f : 0.86f;

    Box3D chassis = {
        vec3_add(base, vec3(0.0f, bodyH * 0.55f, 0.0f)),
        vec3(width * 0.5f, bodyH * 0.5f, length * 0.5f),
        yaw, pitch, roll
    };
    draw_box3d(chassis, body, 1.0f);

    Box3D cabin = {
        car_local_point(0.0f, bodyH + 0.42f, player ? -0.28f : 0.20f,
                        base, yaw, pitch, roll),
        vec3(width * 0.36f, 0.36f, type == TRAFFIC_TRUCK ? 0.72f : 0.58f),
        yaw, pitch, roll
    };
    draw_box3d(cabin, player ? 0x8fd3ff : 0xa9d8ff, 0.92f);

    Box3D hood = {
        car_local_point(0.0f, bodyH + 0.065f, length * 0.23f, base, yaw, pitch, roll),
        vec3(width * 0.34f, 0.045f, length * 0.20f),
        yaw, pitch, roll
    };
    draw_box3d(hood, shade_rgb(body, 1.18f), 0.96f);

    for (int sx = -1; sx <= 1; sx += 2) {
        Box3D lamp = {
            car_local_point(sx * width * 0.27f, bodyH * 0.58f, length * 0.53f,
                            base, yaw, pitch, roll),
            vec3(0.13f, 0.055f, 0.035f),
            yaw, pitch, roll
        };
        draw_box3d(lamp, player ? 0xfff1a8 : 0xffe18a, 0.95f);
    }

    if (player) {
        Box3D spoiler = {
            car_local_point(0.0f, bodyH + 0.22f, -length * 0.55f,
                            base, yaw, pitch, roll),
            vec3(width * 0.44f, 0.045f, 0.10f),
            yaw, pitch, roll
        };
        draw_box3d(spoiler, 0x2b2f36, 0.96f);
    }

    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) {
            Box3D wheel = {
                car_local_point(sx * width * 0.54f, 0.28f, sz * length * 0.32f,
                                base, yaw, pitch, roll),
                vec3(0.17f, 0.25f, 0.36f),
                yaw, pitch, roll
            };
            draw_box3d(wheel, 0x070809, 1.0f);
        }
    }

    if (player && G.car.boosting) {
        Vec3 pts[3] = {
            car_local_point(-0.26f, 0.24f, -length * 0.62f, base, yaw, pitch, roll),
            car_local_point(0.0f, -0.22f, -length * (0.98f + 0.14f * sinf(G.frameCount * 0.7f)),
                            base, yaw, pitch, roll),
            car_local_point(0.26f, 0.24f, -length * 0.62f, base, yaw, pitch, roll)
        };
        draw_world_poly(pts, 3, 0xff7a18, 0.88f);
        Vec3 inner[3] = {
            car_local_point(-0.12f, 0.20f, -length * 0.64f, base, yaw, pitch, roll),
            car_local_point(0.0f, -0.08f, -length * 0.86f, base, yaw, pitch, roll),
            car_local_point(0.12f, 0.20f, -length * 0.64f, base, yaw, pitch, roll)
        };
        draw_world_poly(inner, 3, 0xfff1a8, 0.94f);
    }
}

static void draw_traffic_one(const Traffic *t)
{
    if (t->z - G.car.distance < 4.0f || t->z - G.car.distance > 520.0f) return;
    float yaw = road_yaw_at(t->z);
    Vec3 base = road_point(t->z, t->x, 0.0f);

    if (t->type == TRAFFIC_BARRIER) {
        Box3D barrier = {
            vec3_add(base, vec3(0.0f, 0.38f, 0.0f)),
            vec3(t->w * 0.5f, 0.34f, 0.42f),
            yaw, 0.0f, 0.0f
        };
        draw_box3d(barrier, 0xffb000, 1.0f);
        return;
    }

    draw_vehicle_model(base, yaw, 0.0f, 0.0f, t->color, false, t->type);
}

static void draw_traffic(void)
{
    float last = 9999.0f;
    for (;;) {
        int best = -1;
        float bestRel = -1.0f;
        for (int i = 0; i < MAX_TRAFFIC; i++) {
            if (!G.traffic[i].active) continue;
            float rel = G.traffic[i].z - G.car.distance;
            if (rel > 4.0f && rel < last && rel > bestRel) {
                bestRel = rel;
                best = i;
            }
        }
        if (best < 0) break;
        draw_traffic_one(&G.traffic[best]);
        last = bestRel;
    }
}

static void draw_speed_lines(void)
{
    for (int i = 0; i < MAX_SPEED_LINES; i++) {
        SpeedLine *s = &G.speedLines[i];
        if (!s->active) continue;
        float a = clampf(s->life / 0.25f, 0.0f, 1.0f) * 0.55f;
        draw_line(s->x, s->y, s->x, s->y + s->length, 1.0f + W * 0.002f,
                  0xffffff, a);
    }
}

static void draw_particles(void)
{
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &G.particles[i];
        if (!p->active) continue;
        float a = clampf(p->life / p->maxLife, 0.0f, 1.0f);
        fill_ellipse(p->x, p->y, p->size, p->size, p->color, a);
    }
}

static void draw_player_car(void)
{
    float z = ViewDist + 2.0f;
    Vec3 base = road_point(z, G.car.x, G.car.y);
    float yaw = road_yaw_at(z) + G.car.yaw;
    float pitch = G.car.pitch;
    float roll = G.car.roll;

    Vec3 shadowBase = road_point(z, G.car.x, 0.02f);
    ScreenPoint sp;
    if (camera3d_project(&Cam, shadowBase, &sp))
        fill_ellipse(sp.x, sp.y, 1.0f * sp.scale, 0.33f * sp.scale, 0x05070a, 0.28f);

    draw_vehicle_model(base, yaw, pitch, roll, 0xe64235, true, TRAFFIC_CAR);
}

static void draw_meter(float x, float y, float w, float h,
                       float value, uint32_t fill)
{
    fill_rect(x, y, w, h, 0x071018, 0.68f);
    fill_rect(x + 2, y + 2, (w - 4) * clampf(value, 0.0f, 1.0f), h - 4, fill, 0.92f);
    draw_line(x, y, x + w, y, 1.0f, 0xffffff, 0.24f);
}

static void draw_hud(void)
{
    int sc = W < 760 ? 1 : 2;
    char buf[96];
    snprintf(buf, sizeof buf, "SPD %03d", (int)G.car.speed);
    draw_text_shadow(18, 14, buf,
                     G.car.speed > 185.0f ? 0xfff06a : 0xffffff, 1.0f, sc);
    snprintf(buf, sizeof buf, "DIST %05d", (int)G.car.distance);
    draw_text_shadow(18, 18 + SR_FONT_H * sc, buf, 0xd9f99d, 1.0f, sc);
    snprintf(buf, sizeof buf, "SCORE %06d", G.score);
    draw_text_shadow(18, 22 + SR_FONT_H * sc * 2, buf, 0xffffff, 1.0f, sc);

    float mw = fminf(210.0f, W * 0.22f);
    draw_meter(W - mw - 18.0f, 18.0f, mw, 12.0f * sc,
               G.car.boost / 100.0f, G.car.boost > 28.0f ? 0x16c7f2 : 0xff8a1d);
    draw_text_shadow((int)(W - mw - 18.0f), (int)(34.0f + 10.0f * sc),
                     "BOOST", 0xbdefff, 0.92f, sc);
    draw_meter(W - mw - 18.0f, 58.0f + 10.0f * sc, mw, 12.0f * sc,
               G.car.health / 100.0f, G.car.health > 35.0f ? 0x5ee06b : 0xff4242);
    draw_text_shadow((int)(W - mw - 18.0f), (int)(74.0f + 20.0f * sc),
                     "HULL", 0xd7ffd8, 0.92f, sc);

    if (G.car.airborne) {
        snprintf(buf, sizeof buf, "AIR %.1f", G.car.airTime);
        draw_text_center((int)(H * 0.16f), buf, 0x9ffcff, sc + 1);
    } else if (road_has_ramp(G.car.distance + 72.0f)) {
        draw_text_center((int)(H * 0.16f), "RAMP", 0xffd166, sc + 1);
    }
}

static void draw_title_overlay(void)
{
    int titleScale = W > 1050 ? 5 : (W > 760 ? 4 : 3);
    int y = (int)(H * 0.16f);
    draw_text_center(y, "PLEB DRIVER", 0xffffff, titleScale);
    draw_text_center(y + SR_FONT_H * titleScale + 22, "PRESS ENTER", 0xffd166,
                     titleScale > 3 ? 2 : 1);
    if (G.bestScore > 0) {
        char buf[64];
        snprintf(buf, sizeof buf, "BEST %06d", G.bestScore);
        draw_text_center(y + SR_FONT_H * titleScale + 58, buf, 0xd9f99d, 2);
    }
}

static void draw_end_overlay(void)
{
    fill_rect(0, 0, W, H, 0x05070d, G.state == GS_CRASHED ? 0.18f : 0.44f);
    if (G.state == GS_CRASHED) {
        draw_text_center((int)(H * 0.22f), "IMPACT", 0xffe08a, W > 760 ? 4 : 3);
        return;
    }

    int sc = W > 850 ? 4 : 3;
    char buf[96];
    draw_text_center((int)(H * 0.18f), "CRASHED", 0xff7777, sc);
    snprintf(buf, sizeof buf, "SCORE %06d", G.score);
    draw_text_center((int)(H * 0.18f + SR_FONT_H * sc + 26), buf, 0xffffff, 2);
    snprintf(buf, sizeof buf, "BEST %06d", G.bestScore);
    draw_text_center((int)(H * 0.18f + SR_FONT_H * sc + 64), buf, 0xd9f99d, 2);
    draw_text_center((int)(H * 0.18f + SR_FONT_H * sc + 112), "PRESS ENTER", 0xffd166, 2);
}

void render_frame(void)
{
    if (!fb || !canvas.px) return;
    setup_camera();
    clear_scene();
    draw_projected_road();
    draw_speed_lines();
    draw_traffic();
    if (G.state != GS_TITLE)
        draw_hud();
    draw_player_car();
    draw_particles();

    if (G.state == GS_TITLE)
        draw_title_overlay();
    else if (G.state == GS_CRASHED || G.state == GS_GAMEOVER)
        draw_end_overlay();

    if (G.screenFlash > 0.01f)
        fill_rect(0, 0, W, H, 0xffffff, G.screenFlash * 0.42f);
}
