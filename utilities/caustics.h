#ifndef _CAUSTICS_
#define _CAUSTICS_

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "bvh.h"
#include "color.h"
#include "light.h"
#include "material.h"
#include "sampler.h"

typedef struct photon photon;
struct photon {
  double position[3];
  double side[3];
  double direction[3];
  color_RGB power;
};

typedef struct caustic_map caustic_map;
struct caustic_map {
  size_t length;
  photon *photons;
  size_t mask;
  size_t *starts;
  double radius;
};

typedef struct caustic_options caustic_options;
struct caustic_options {
  size_t photons;
  double radius;
  size_t bounces;
  size_t threads;
  uint64_t seed;
};

caustic_map new_caustic_map(const bvh_tree *tree, const light_set *lights, caustic_options options);
void free_caustic_map(caustic_map *map);
color_RGB get_caustic_light(const caustic_map *restrict map, vector point, const scatter *restrict surface);

#endif
