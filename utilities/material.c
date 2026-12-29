#include "material.h"

#define MIN_WIDE_HEIGHT 0.003

static normal reflect(normal direction, normal axis) {
  return sub_vector(direction, multiply(axis, 2.0 * dot(direction, axis)));
}

static size_t find_medium(const medium_stack *stack, size_t id) {
  for (size_t i = stack->length - 1; i > 0; i--) {
    if (stack->ids[i] == id) {
      return i;
    }
  }
  return 0;
}

void cross_medium(medium_stack *stack, const object *source) {
  size_t position = find_medium(stack, source->id);
  if (position == 0) {
    stack->elements[stack->length] = source->material.refractive_index;
    stack->ids[stack->length] = source->id;
    stack->length++;
    return;
  }
  for (size_t i = position; i + 1 < stack->length; i++) {
    stack->elements[i] = stack->elements[i + 1];
    stack->ids[i] = stack->ids[i + 1];
  }
  stack->length--;
}

static double get_next_index(const medium_stack *stack, const object *source) {
  size_t position = find_medium(stack, source->id);
  if (position == 0) {
    return source->material.refractive_index;
  }
  return position == stack->length - 1 ? stack->elements[position - 1] : stack->elements[stack->length - 1];
}

static double get_fresnel(double n1, double n2, double cos_i, double cos_t) {
  double parallel = (n2 * cos_i - n1 * cos_t) / (n2 * cos_i + n1 * cos_t);
  double perpendicular = (n1 * cos_i - n2 * cos_t) / (n1 * cos_i + n2 * cos_t);
  return 0.5 * (parallel * parallel + perpendicular * perpendicular);
}

scatter new_scatter(const collition *hit, normal incoming, const medium_stack *stack) {
  const properties *material = &hit->source->material;
  scatter result = {.diffuse_weight = 0.0};

  normal geometric = hit->geometric_normal;
  if (dot(geometric, incoming) > 0.0) {
    geometric = multiply(geometric, -1.0);
  }
  normal shading = hit->surface_normal;
  if (dot(shading, geometric) < 0.0) {
    shading = multiply(shading, -1.0);
  }
  double facing = dot(shading, incoming);
  if (facing > -0.001) {
    shading = to_normal(sub_vector(shading, multiply(incoming, facing + 0.001)));
  }
  result.geometric_normal = geometric;
  result.shading_normal = shading;

  double half_angle = M_PI * material->angle_spread_reflect / 360.0;
  double half_sine = sin(half_angle / 2.0);
  cone lobe = {
      .weight = 0.0,
      .height = 2.0 * half_sine * half_sine,
      .is_sharp = material->angle_spread_reflect < ERROR
  };
  result.reflected = lobe;
  result.reflected.axis = to_normal(reflect(incoming, shading));
  result.refracted = lobe;

  if (!material->is_dielectric) {
    result.diffuse_weight = material->p_diffract;
    result.reflected.weight = 1.0 - material->p_diffract;
    return result;
  }

  double n1 = stack->elements[stack->length - 1];
  double n2 = get_next_index(stack, hit->source);
  double n = n1 / n2;
  double cos_i = fmin(1.0, -dot(shading, incoming));
  double cos_t2 = 1.0 - n * n * (1.0 - cos_i * cos_i);
  if (cos_t2 <= 0.0) {
    result.reflected.weight = 1.0;
    return result;
  }
  double cos_t = sqrt(cos_t2);
  double fresnel = get_fresnel(n1, n2, cos_i, cos_t);
  result.reflected.weight = fresnel;
  result.refracted.weight = 1.0 - fresnel;
  result.refracted.axis =
      to_normal(add_vector(multiply(incoming, n), multiply(shading, n * cos_i - cos_t)));
  return result;
}

static normal to_world(normal axis, double x, double y, double z) {
  normal tangent;
  normal bitangent;
  get_basis(axis, &tangent, &bitangent);
  return to_normal(add_vector(add_vector(multiply(tangent, x), multiply(bitangent, y)), multiply(axis, z)));
}

static normal sample_cone(const cone *lobe, double u, double v) {
  if (lobe->is_sharp) {
    return lobe->axis;
  }
  double drop = u * lobe->height;
  double r = sqrt(drop * (2.0 - drop));
  double theta = 2.0 * M_PI * v;
  return to_world(lobe->axis, r * cos(theta), r * sin(theta), 1.0 - drop);
}

static normal sample_cosine(normal axis, double u, double v) {
  double r = sqrt(u);
  double theta = 2.0 * M_PI * v;
  return to_world(axis, r * cos(theta), r * sin(theta), sqrt(1.0 - u));
}

static double get_cone_density(const cone *lobe, normal direction, normal mirrored) {
  if (lobe->is_sharp || lobe->weight <= 0.0) {
    return 0.0;
  }
  double limit = 1.0 - lobe->height;
  double hits = (dot(direction, lobe->axis) >= limit ? 1.0 : 0.0) + (dot(mirrored, lobe->axis) >= limit ? 1.0 : 0.0);
  return hits * lobe->weight / (2.0 * M_PI * lobe->height);
}

static bool is_wide_cone(const cone *lobe) {
  return !lobe->is_sharp && lobe->height >= MIN_WIDE_HEIGHT;
}

double get_wide_density(const scatter *restrict surface, normal direction) {
  normal mirrored = reflect(direction, surface->geometric_normal);
  double cosine = fmax(0.0, dot(direction, surface->shading_normal)) + fmax(0.0, dot(mirrored, surface->shading_normal));
  double density = surface->diffuse_weight * cosine / M_PI;
  if (is_wide_cone(&surface->reflected)) {
    density += get_cone_density(&surface->reflected, direction, mirrored);
  }
  return density;
}

double get_scatter_density(const scatter *restrict surface, normal direction) {
  normal mirrored = reflect(direction, surface->geometric_normal);
  if (dot(direction, surface->geometric_normal) <= 0.0) {
    return get_cone_density(&surface->refracted, direction, mirrored);
  }
  double cosine = fmax(0.0, dot(direction, surface->shading_normal)) + fmax(0.0, dot(mirrored, surface->shading_normal));
  return surface->diffuse_weight * cosine / M_PI + get_cone_density(&surface->reflected, direction, mirrored);
}

bool is_scatter_sharp(const scatter *restrict surface) {
  return surface->diffuse_weight <= 0.0 && surface->reflected.is_sharp;
}

scatter_sample sample_scatter(const scatter *restrict surface, sampler *random) {
  scatter_sample result = {.is_sharp = false, .is_refracted = false, .is_wide = false};
  double choice = next_sample(random);
  double u;
  double v;
  next_sample_2d(random, &u, &v);

  if (choice < surface->diffuse_weight) {
    result.direction = sample_cosine(surface->shading_normal, u, v);
    result.is_wide = true;
  } else if (choice < surface->diffuse_weight + surface->reflected.weight || surface->refracted.weight <= 0.0) {
    result.direction = sample_cone(&surface->reflected, u, v);
    result.is_sharp = surface->reflected.is_sharp;
    result.is_wide = is_wide_cone(&surface->reflected);
  } else {
    result.direction = sample_cone(&surface->refracted, u, v);
    result.is_sharp = surface->refracted.is_sharp;
    result.is_refracted = true;
  }

  double side = dot(result.direction, surface->geometric_normal);
  if ((side < 0.0) != result.is_refracted) {
    result.direction = reflect(result.direction, surface->geometric_normal);
  }
  result.density = result.is_sharp ? 0.0 : get_scatter_density(surface, result.direction);
  return result;
}
