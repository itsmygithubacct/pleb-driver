#include "scene3d.h"
#include <math.h>

Vec3 vec3(float x, float y, float z)
{
    Vec3 v = { x, y, z };
    return v;
}

Vec3 vec3_add(Vec3 a, Vec3 b)
{
    return vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}

Vec3 vec3_sub(Vec3 a, Vec3 b)
{
    return vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

Vec3 vec3_scale(Vec3 v, float s)
{
    return vec3(v.x * s, v.y * s, v.z * s);
}

float vec3_dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 vec3_cross(Vec3 a, Vec3 b)
{
    return vec3(a.y * b.z - a.z * b.y,
                a.z * b.x - a.x * b.z,
                a.x * b.y - a.y * b.x);
}

Vec3 vec3_norm(Vec3 v)
{
    float len = sqrtf(vec3_dot(v, v));
    if (len <= 0.00001f) return vec3(0.0f, 0.0f, 0.0f);
    return vec3_scale(v, 1.0f / len);
}

static Vec3 rotate_inverse(Vec3 v, float yaw, float pitch, float roll)
{
    float cy = cosf(yaw), sy = sinf(yaw);
    float x1 = v.x * cy - v.z * sy;
    float z1 = v.x * sy + v.z * cy;

    float cp = cosf(pitch), sp = sinf(pitch);
    float y2 = v.y * cp - z1 * sp;
    float z2 = v.y * sp + z1 * cp;

    float cr = cosf(roll), sr = sinf(roll);
    float x3 = x1 * cr - y2 * sr;
    float y3 = x1 * sr + y2 * cr;
    return vec3(x3, y3, z2);
}

Vec3 scene3d_rotate(Vec3 v, float yaw, float pitch, float roll)
{
    float cp = cosf(pitch), sp = sinf(pitch);
    float y1 = v.y * cp - v.z * sp;
    float z1 = v.y * sp + v.z * cp;

    float cr = cosf(roll), sr = sinf(roll);
    float x2 = v.x * cr - y1 * sr;
    float y2 = v.x * sr + y1 * cr;

    float cy = cosf(yaw), sy = sinf(yaw);
    return vec3(x2 * cy + z1 * sy, y2, -x2 * sy + z1 * cy);
}

Camera3D camera3d_make(int screenW, int screenH, Vec3 pos,
                       float yaw, float pitch, float roll,
                       float fovDegrees, float centerY)
{
    Camera3D cam;
    cam.pos = pos;
    cam.yaw = yaw;
    cam.pitch = pitch;
    cam.roll = roll;
    cam.screenW = screenW;
    cam.screenH = screenH;
    cam.cx = screenW * 0.5f;
    cam.cy = centerY;
    cam.nearZ = 2.0f;
    cam.farZ = 900.0f;

    float fov = fovDegrees * 0.01745329252f;
    cam.focal = (screenH * 0.5f) / tanf(fov * 0.5f);
    return cam;
}

bool camera3d_project(const Camera3D *cam, Vec3 world, ScreenPoint *out)
{
    Vec3 rel = vec3_sub(world, cam->pos);
    Vec3 p = rotate_inverse(rel, cam->yaw, cam->pitch, cam->roll);
    if (p.z <= cam->nearZ || p.z >= cam->farZ) return false;

    out->x = cam->cx + (p.x * cam->focal) / p.z;
    out->y = cam->cy - (p.y * cam->focal) / p.z;
    out->depth = p.z;
    out->scale = cam->focal / p.z;
    return true;
}

void scene3d_box_vertices(const Box3D *box, Vec3 out[8])
{
    Vec3 local[8] = {
        { -box->half.x, -box->half.y, -box->half.z },
        {  box->half.x, -box->half.y, -box->half.z },
        {  box->half.x,  box->half.y, -box->half.z },
        { -box->half.x,  box->half.y, -box->half.z },
        { -box->half.x, -box->half.y,  box->half.z },
        {  box->half.x, -box->half.y,  box->half.z },
        {  box->half.x,  box->half.y,  box->half.z },
        { -box->half.x,  box->half.y,  box->half.z },
    };

    for (int i = 0; i < 8; i++)
        out[i] = vec3_add(box->center,
                          scene3d_rotate(local[i], box->yaw, box->pitch, box->roll));
}

float scene3d_face_depth(const Camera3D *cam, const Vec3 *verts,
                         const int *indices, int count)
{
    float total = 0.0f;
    int used = 0;
    for (int i = 0; i < count; i++) {
        Vec3 rel = vec3_sub(verts[indices[i]], cam->pos);
        Vec3 p = rotate_inverse(rel, cam->yaw, cam->pitch, cam->roll);
        total += p.z;
        used++;
    }
    return used ? total / used : 0.0f;
}

float scene3d_face_light(const Vec3 *verts, const int *indices,
                         int count, Vec3 lightDir)
{
    if (count < 3) return 0.6f;
    Vec3 a = verts[indices[0]];
    Vec3 b = verts[indices[1]];
    Vec3 c = verts[indices[2]];
    Vec3 n = vec3_norm(vec3_cross(vec3_sub(b, a), vec3_sub(c, a)));
    lightDir = vec3_norm(lightDir);
    float d = fabsf(vec3_dot(n, lightDir));
    return 0.42f + d * 0.58f;
}
