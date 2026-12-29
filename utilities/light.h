#ifndef _LIGHT_
#define _LIGHT_

#include <stdbool.h>
#include <stdlib.h>
#include "geometric/algebra.h"
#include "geometric/plane.h"
#include "geometric/polygon.h"
#include "geometric/sphere.h"
#include "color.h"
#include "dynamic_array.h"
#include "object.h"

typedef struct light_set light_set;
struct light_set {
  object_array objects;
  double *cumulative;
};

typedef struct light_sample light_sample;
struct light_sample {
  normal direction;
  double distance;
  double density;
  color_RGB color;
};

typedef struct light_point light_point;
struct light_point {
  vector point;
  normal surface_normal;
  double density;
  bool is_two_sided;
  color_RGB color;
};

light_set new_light_set(object **objects, size_t length);
void free_light_set(light_set *lights);
light_sample sample_light(const light_set *restrict lights, vector origin, double choice, double u, double v);
light_point sample_light_point(const light_set *restrict lights, double choice, double u, double v);
double get_light_density(const collition *hit, vector origin, normal direction);
color_RGB get_emitted_color(const object *source);

#endif
