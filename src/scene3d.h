#ifndef SCENE3D_H
#define SCENE3D_H

#include <stdbool.h>

typedef struct {
    float x, y, z;
} Vec3;

typedef struct {
    float x, y;
    float depth;
    float scale;
} ScreenPoint;

typedef struct {
    Vec3 pos;
    float yaw, pitch, roll;
    float focal;
    float cx, cy;
    float nearZ, farZ;
    int screenW, screenH;
} Camera3D;

typedef struct {
    Vec3 center;
    Vec3 half;
    float yaw, pitch, roll;
} Box3D;

Vec3 vec3(float x, float y, float z);
Vec3 vec3_add(Vec3 a, Vec3 b);
Vec3 vec3_sub(Vec3 a, Vec3 b);
Vec3 vec3_scale(Vec3 v, float s);
float vec3_dot(Vec3 a, Vec3 b);
Vec3 vec3_cross(Vec3 a, Vec3 b);
Vec3 vec3_norm(Vec3 v);

Camera3D camera3d_make(int screenW, int screenH, Vec3 pos,
                       float yaw, float pitch, float roll,
                       float fovDegrees, float centerY);
bool camera3d_project(const Camera3D *cam, Vec3 world, ScreenPoint *out);

Vec3 scene3d_rotate(Vec3 v, float yaw, float pitch, float roll);
void scene3d_box_vertices(const Box3D *box, Vec3 out[8]);
float scene3d_face_depth(const Camera3D *cam, const Vec3 *verts,
                         const int *indices, int count);
float scene3d_face_light(const Vec3 *verts, const int *indices,
                         int count, Vec3 lightDir);

#endif
