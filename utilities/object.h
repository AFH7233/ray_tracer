#ifndef _OBJECT_3D_
#define _OBJECT_3D_

#include <stdbool.h>
#include "geometric/box.h"
#include "color.h"
#include "geometric/ray.h"

typedef struct properties properties;
struct properties {
  color_RGB color;
  double emmitance;
  double p_diffract;
  double angle_spread_reflect;
  double refractive_index;
  bool is_dielectric;
  bool is_absorbing;
};

enum object_shape { SHAPE_SPHERE, SHAPE_PLANE, SHAPE_TRIANGLE };
typedef enum object_shape object_shape;

typedef struct object object;
struct object {
  size_t id;
  object_shape shape;
  box bounding_box;
  double surface_area;
  double light_probability;
  properties material;
  void *geometry;
  double (*get_geometry_distance)(void *, const ray *);
  geometry_surface (*get_geometry_surface)(void *, vector);
  void (*transform_geometry)(matrix, void *);
  box (*get_bounding_box)(void *);
};

typedef struct collition collition;
struct collition {
  object *source;
  double distance;
  normal surface_normal;
  normal geometric_normal;
  vector point;
};

collition get_collition(object *restrict object_3D, const ray *pixel_ray, double distance);
void transform_object(matrix transformation, object *object_3D);
#endif
