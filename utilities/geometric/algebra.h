#ifndef _ALGEBRA_
#define _ALGEBRA_
#include <stdlib.h>
#include <tgmath.h>

#include "../random_generator.h"

#define RAND(a, b) fast_rand(a, b)
#define RAND_INT(a, b) (long)(fast_rand(a, b))

#define divide(a, k) scale_vector(a, (1.0 / k))
#define multiply(a, k) scale_vector(a, k)
#define new_vector(a, b, c) (vector){.x = a, .y = b, .z = c, .w = 1.0}
#define new_normal(a, b, c)                                                    \
  to_normal((vector){.x = a, .y = b, .z = c, .w = 0.0})
#define new_matrix(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p)             \
  (matrix) {                                                                   \
    .elements = { {a, b, c, d}, {e, f, g, h}, {i, j, k, l}, {m, n, o, p} }     \
  }
#define identity_matrix                                                        \
  (matrix) {                                                                   \
    .elements = {                                                              \
      {1.0, 0.0, 0.0, 0.0},                                                    \
      {0.0, 1.0, 0.0, 0.0},                                                    \
      {0.0, 0.0, 1.0, 0.0},                                                    \
      {0.0, 0.0, 0.0, 1.0}                                                     \
    }                                                                          \
  }
#define origin_vector (vector){.x = 0.0, .y = 0.0, .z = 0.0, .w = 0.0}
#define ERROR 0.000001

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct vector vector;
struct vector {
  double x;
  double y;
  double z;
  double w;
};
typedef vector normal;

typedef struct matrix matrix;
struct matrix {
  double elements[4][4];
};

static inline double dot(vector a, vector b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline vector cross(vector a, vector b) {
  vector c = {.x = 0, .y = 0, .z = 0};
  c.x = (a.y * b.z) - (a.z * b.y);
  c.y = (a.z * b.x) - (a.x * b.z);
  c.z = (a.x * b.y) - (a.y * b.x);
  c.w = a.w * b.w;
  return c;
}

static inline double norma(vector a) {
  return sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
}

static inline vector normalize(vector a) {
  double norm = norma(a);
  vector c = {.x = 0, .y = 0, .z = 0};
  c.x = a.x / norm;
  c.y = a.y / norm;
  c.z = a.z / norm;
  c.w = a.w;
  return c;
}

static inline vector scale_vector(vector a, double k) {
  vector c = {.x = 0, .y = 0, .z = 0};
  c.x = a.x * k;
  c.y = a.y * k;
  c.z = a.z * k;
  c.w = a.w;
  return c;
}

static inline vector add_vector(vector a, vector b) {
  vector c = {.x = 0, .y = 0, .z = 0};
  c.x = a.x + b.x;
  c.y = a.y + b.y;
  c.z = a.z + b.z;
  c.w = a.w * b.w;
  return c;
}

static inline vector sub_vector(vector a, vector b) {
  vector c = {.x = 0, .y = 0, .z = 0};
  c.x = a.x - b.x;
  c.y = a.y - b.y;
  c.z = a.z - b.z;
  c.w = a.w * b.w;
  return c;
}

static inline void get_basis(normal axis, normal *tangent, normal *bitangent) {
  double sign = copysign(1.0, axis.z);
  double a = -1.0 / (sign + axis.z);
  double b = axis.x * axis.y * a;
  *tangent = (normal){.x = 1.0 + sign * axis.x * axis.x * a,
                      .y = sign * b,
                      .z = -sign * axis.x,
                      .w = 0.0};
  *bitangent = (normal){
      .x = b, .y = sign + axis.y * axis.y * a, .z = -axis.y, .w = 0.0};
}

static inline vector to_normal(vector a) {
  vector c = normalize(a);
  c.w = 0.0;
  return c;
}

vector transform(matrix matriz, vector a);
matrix mul_matrix(matrix a, matrix b);

matrix get_transformation(double rx, double ry, double rz, double tx, double ty,
                          double tz);

normal random_sphere_direction(normal direction, double cone_angle_degree);

#endif
