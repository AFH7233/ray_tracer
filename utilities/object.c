#include "object.h"

collition get_collition(object *restrict object_3D, const ray *pixel_ray, double distance) {
  vector point = get_ray_point((*pixel_ray), distance);
  geometry_surface surface = object_3D->get_geometry_surface(object_3D->geometry, point);
  collition result = {
      .source = object_3D,
      .distance = distance,
      .surface_normal = surface.surface_normal,
      .geometric_normal = surface.geometric_normal,
      .point = point
  };
  return result;
}

void transform_object(matrix transformation, object *object_3D) {
  object_3D->transform_geometry(transformation, object_3D->geometry);
  object_3D->bounding_box = object_3D->get_bounding_box(object_3D->geometry);
  return;
}
