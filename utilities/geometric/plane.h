#ifndef _PLANE_
#define _PLANE_

#include "algebra.h"
#include "ray.h"
#include "box.h"

typedef struct plane plane;
struct plane {
  double radio;
  normal surface_normal;
  vector center;
};

double get_plane_distance(plane *restrict circle, const ray *pixel_ray);
geometry_surface get_plane_surface(plane *restrict circle, vector point);
void transform_plane_with_mutation(matrix transformation, plane *circle);
box get_plane_bounding_box(plane *restrict  circle);
double get_plane_area(plane *restrict  circle);

#endif
