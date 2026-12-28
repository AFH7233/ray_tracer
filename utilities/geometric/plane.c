
#include "plane.h"

double get_plane_distance(plane *restrict circle, const ray *pixel_ray) {
  double p_dot_n = dot(circle->surface_normal, pixel_ray->direction);
  if (fabs(p_dot_n) < ERROR) {
    return INFINITY;
  }
  double t = dot(sub_vector(circle->center, pixel_ray->origin), circle->surface_normal) / p_dot_n;

  if (t < ERROR) {
    return INFINITY;
  }

  vector point_to_center = sub_vector(get_ray_point((*pixel_ray), t), circle->center);
  if (dot(point_to_center, point_to_center) > circle->radio * circle->radio) {
    return INFINITY;
  }
  return t;
}

geometry_surface get_plane_surface(plane *restrict circle, vector point) {
  (void) point;
  geometry_surface result = {
      .surface_normal = circle->surface_normal,
      .geometric_normal = circle->surface_normal
  };
  return result;
}

void transform_plane_with_mutation(matrix transformation, plane *circle) {
  circle->center = transform(transformation, circle->center);
  circle->surface_normal = transform(transformation, circle->surface_normal);
}

box get_plane_bounding_box(plane *restrict  circle) {
  normal n = circle->surface_normal;
  double extent_x = circle->radio * sqrt(fmax(0.0, 1.0 - n.x * n.x)) + ERROR;
  double extent_y = circle->radio * sqrt(fmax(0.0, 1.0 - n.y * n.y)) + ERROR;
  double extent_z = circle->radio * sqrt(fmax(0.0, 1.0 - n.z * n.z)) + ERROR;

  box aabb = {
      .max_x = circle->center.x + extent_x,
      .max_y = circle->center.y + extent_y,
      .max_z = circle->center.z + extent_z,
      .min_x = circle->center.x - extent_x,
      .min_y = circle->center.y - extent_y,
      .min_z = circle->center.z - extent_z,
      .center = circle->center
  };

  return aabb;
}

double get_plane_area(plane *restrict  circle) {
  return M_PI * circle->radio * circle->radio;
}
