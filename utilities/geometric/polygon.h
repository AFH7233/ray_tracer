#ifndef _POLYGON_
#define _POLYGON_

#include "algebra.h"
#include "ray.h"
#include "box.h"

typedef struct polygon polygon;
struct polygon {
  size_t num_vertices;
  vector *vertices;
  normal *normals;
  bool is_transformed;
};

typedef struct face face;
struct face {
  polygon *cloud;
  size_t indices_vertex[3];
  size_t index_normal;
  bool has_surface_normal;
};

static inline double get_triangle_distance(vector vertex_a, vector edge_ba, vector edge_ca, const ray *pixel_ray) {
  vector h = cross(pixel_ray->direction, edge_ca);
  double a = dot(edge_ba, h);
  if (a == 0.0) {
    return INFINITY;
  }

  double f = 1.0 / a;
  vector s = sub_vector(pixel_ray->origin, vertex_a);
  double u = f * dot(s, h);
  if (!(u >= 0.0 && u <= 1.0)) {
    return INFINITY;
  }

  vector q = cross(s, edge_ba);
  double v = f * dot(pixel_ray->direction, q);
  if (!(v >= 0.0 && (u + v) <= 1.0)) {
    return INFINITY;
  }

  double distance = f * dot(edge_ca, q);
  return distance > ERROR ? distance : INFINITY;
}

double get_face_distance(face *restrict surface, const ray *pixel_ray);
geometry_surface get_face_surface(face *restrict surface, vector point);
void transform_face_with_mutation(matrix transformation, face *surface);
geometry_surface get_face_surface_face_normal(face *restrict surface, vector point);
void transform_face_with_mutation_face_normal(matrix transformation, face *surface);
box get_face_bounding_box(face *restrict  surface);
double get_face_area(face *restrict  surface);

#endif
