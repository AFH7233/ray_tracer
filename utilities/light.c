#include "light.h"

light_set new_light_set(object **objects, size_t length) {
  light_set lights = {.objects = new_array(), .cumulative = NULL};
  double total = 0.0;
  for (size_t i = 0; i < length; i++) {
    object *source = objects[i];
    color_RGB color = get_emitted_color(source);
    source->light_probability = (color.red + color.green + color.blue) * source->surface_area;
    if (source->light_probability > 0.0) {
      total += source->light_probability;
      array_push(&lights.objects, source);
    }
  }

  lights.cumulative = calloc(lights.objects.length + 1, sizeof(double));
  double accumulated = 0.0;
  for (size_t i = 0; i < lights.objects.length; i++) {
    object *source = lights.objects.elements[i];
    source->light_probability /= total;
    accumulated += source->light_probability;
    lights.cumulative[i] = accumulated;
  }
  return lights;
}

void free_light_set(light_set *lights) {
  free(lights->objects.elements);
  free(lights->cumulative);
}

color_RGB get_emitted_color(const object *source) {
  return scale_color(source->material.color, source->material.emmitance);
}

static double get_sphere_density(const sphere *bola, vector origin) {
  vector to_center = sub_vector(bola->center, origin);
  double sine2 = bola->radio * bola->radio / dot(to_center, to_center);
  if (!(sine2 < 1.0)) {
    return 0.0;
  }
  double height = sine2 / (1.0 + sqrt(1.0 - sine2));
  return 1.0 / (2.0 * M_PI * height);
}

static normal sample_sphere(const sphere *bola, vector origin, double u, double v) {
  vector to_center = sub_vector(bola->center, origin);
  double sine2 = fmin(1.0, bola->radio * bola->radio / dot(to_center, to_center));
  double drop = u * sine2 / (1.0 + sqrt(1.0 - sine2));
  double r = sqrt(drop * (2.0 - drop));
  double theta = 2.0 * M_PI * v;
  normal axis = to_normal(to_center);
  normal tangent;
  normal bitangent;
  get_basis(axis, &tangent, &bitangent);
  return to_normal(add_vector(add_vector(multiply(tangent, r * cos(theta)), multiply(bitangent, r * sin(theta))),
                              multiply(axis, 1.0 - drop)));
}

static vector sample_plane(const plane *circle, double u, double v) {
  normal tangent;
  normal bitangent;
  get_basis(circle->surface_normal, &tangent, &bitangent);
  double r = circle->radio * sqrt(u);
  double theta = 2.0 * M_PI * v;
  return add_vector(circle->center,
                    add_vector(multiply(tangent, r * cos(theta)), multiply(bitangent, r * sin(theta))));
}

static vector sample_face(const face *surface, double u, double v) {
  vector *vertices = surface->cloud->vertices;
  vector a = vertices[surface->indices_vertex[0]];
  vector b = vertices[surface->indices_vertex[1]];
  vector c = vertices[surface->indices_vertex[2]];
  double root = sqrt(u);
  return add_vector(add_vector(multiply(a, 1.0 - root), multiply(b, root * (1.0 - v))), multiply(c, root * v));
}

double get_light_density(const collition *hit, vector origin, normal direction) {
  const object *source = hit->source;
  if (source->shape == SHAPE_SPHERE) {
    return source->light_probability * get_sphere_density(source->geometry, origin);
  }
  double cosine = fabs(dot(hit->geometric_normal, direction));
  if (cosine < ERROR) {
    return 0.0;
  }
  return source->light_probability * hit->distance * hit->distance / (cosine * source->surface_area);
}

static object *choose_light(const light_set *restrict lights, double choice) {
  size_t low = 0;
  size_t high = lights->objects.length - 1;
  while (low < high) {
    size_t middle = (low + high) / 2;
    if (choice < lights->cumulative[middle]) {
      high = middle;
    } else {
      low = middle + 1;
    }
  }

  return lights->objects.elements[low];
}

light_point sample_light_point(const light_set *restrict lights, double choice, double u, double v) {
  const object *source = choose_light(lights, choice);
  light_point result = {
      .density = source->light_probability / source->surface_area,
      .is_two_sided = source->shape != SHAPE_SPHERE,
      .color = get_emitted_color(source)
  };
  if (source->shape == SHAPE_SPHERE) {
    const sphere *bola = source->geometry;
    double z = 1.0 - 2.0 * u;
    double r = sqrt(fmax(0.0, 1.0 - z * z));
    double theta = 2.0 * M_PI * v;
    result.surface_normal = new_normal(r * cos(theta), r * sin(theta), z);
    result.point = add_vector(bola->center, multiply(result.surface_normal, bola->radio));
  } else {
    result.point = source->shape == SHAPE_PLANE ? sample_plane(source->geometry, u, v)
                                                : sample_face(source->geometry, u, v);
    result.surface_normal = source->get_geometry_surface(source->geometry, result.point).geometric_normal;
  }
  return result;
}

light_sample sample_light(const light_set *restrict lights, vector origin, double choice, double u, double v) {
  object *source = choose_light(lights, choice);
  light_sample result = {.density = 0.0, .color = get_emitted_color(source)};
  if (source->shape == SHAPE_SPHERE) {
    result.direction = sample_sphere(source->geometry, origin, u, v);
  } else {
    vector point = source->shape == SHAPE_PLANE ? sample_plane(source->geometry, u, v)
                                                : sample_face(source->geometry, u, v);
    result.direction = to_normal(sub_vector(point, origin));
  }

  ray shadow_ray = new_ray(origin, result.direction);
  result.distance = source->get_geometry_distance(source->geometry, &shadow_ray);
  if (isfinite(result.distance)) {
    collition hit = get_collition(source, &shadow_ray, result.distance);
    result.density = get_light_density(&hit, origin, result.direction);
  }
  return result;
}
