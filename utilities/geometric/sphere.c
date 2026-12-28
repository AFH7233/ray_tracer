#include "sphere.h"

double get_sphere_distance(sphere *restrict bola, const ray *pixel_ray) {
  vector ray_sphere = sub_vector(pixel_ray->origin, bola->center);
  double b = dot(pixel_ray->direction, ray_sphere);
  vector closest = sub_vector(ray_sphere, multiply(pixel_ray->direction, b));
  double discriminante = bola->radio * bola->radio - dot(closest, closest);
  if (discriminante < 0.0) {
    return INFINITY;
  }
  double c = sqrt(discriminante);
  if (-b - c > ERROR) {
    return -b - c;
  }
  return -b + c > ERROR ? -b + c : INFINITY;
}

geometry_surface get_sphere_surface(sphere *restrict bola, vector point) {
  normal outward = to_normal(sub_vector(point, bola->center));
  geometry_surface result = {
      .surface_normal = outward,
      .geometric_normal = outward
  };
  return result;
}

void transform_sphere_with_mutation(matrix transformation, sphere *restrict  bola) {
  bola->center = transform(transformation, bola->center);
}

box get_sphere_bounding_box(sphere *restrict  bola) {
  box aabb = {
      .max_x = bola->center.x + bola->radio,
      .max_y = bola->center.y + bola->radio,
      .max_z = bola->center.z + bola->radio,
      .min_x = bola->center.x - bola->radio,
      .min_y = bola->center.y - bola->radio,
      .min_z = bola->center.z - bola->radio,
      .center = bola->center
  };
  return aabb;
}

double get_sphere_area(sphere *restrict  bola) {
  return 4 * M_PI * bola->radio * bola->radio;
}
