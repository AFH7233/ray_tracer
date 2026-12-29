#ifndef _THREAD_UTIL_
#define _THREAD_UTIL_
#include "bvh.h"
#include "caustics.h"
#include "color.h"
#include "environment.h"
#include "light.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct render_job render_job;
struct render_job {
  size_t rays_per_pixel;
  size_t width;
  size_t height;
  size_t bounces;
  double aspect;
  double distance;
  double noise_threshold;
  uint64_t seed;
  const bvh_tree *tree;
  const light_set *lights;
  const caustic_map *caustics;
  const environment *surroundings;
  color_RGB *pixels;
  size_t regions_width;
  size_t regions_total;
  atomic_size_t next_region;
  atomic_size_t traced_rays;
  size_t finished_regions;
  pthread_mutex_t progress_lock;
};

#endif
