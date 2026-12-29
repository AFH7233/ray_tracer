#include "caustics.h"

#define MIN_ROULETTE_CROSSINGS 6
#define RADIUS_RATIO 0.01
#define MIN_ALIGNMENT 0.7
#define MIN_COSINE 0.01

typedef struct target target;
struct target {
  size_t id;
  double min[3];
  double max[3];
  vector center;
  double radius;
};

typedef struct target_list target_list;
struct target_list {
  size_t length;
  target *elements;
};

typedef struct photon_task photon_task;
struct photon_task {
  const bvh_tree *tree;
  const light_set *lights;
  const target_list *targets;
  caustic_options options;
  size_t start;
  size_t end;
  size_t length;
  size_t cap;
  photon *photons;
};

static void *allocate(size_t count, size_t size) {
  void *result = calloc(count > 0 ? count : 1, size);
  if (result == NULL) {
    fprintf(stderr, "No memory for the caustic photons\n");
    exit(EXIT_FAILURE);
  }
  return result;
}

static target_list new_target_list(const bvh_tree *tree) {
  size_t cap = 8;
  target_list targets = {.length = 0, .elements = allocate(cap, sizeof(target))};
  for (size_t i = 0; i < tree->objects.length; i++) {
    const object *source = tree->objects.elements[i];
    if (!source->material.is_dielectric || source->material.is_absorbing) {
      continue;
    }
    if (targets.length == 0 || targets.elements[targets.length - 1].id != source->id) {
      if (targets.length == cap) {
        target *previous = targets.elements;
        targets.elements = allocate(cap * 2, sizeof(target));
        memcpy(targets.elements, previous, cap * sizeof(target));
        free(previous);
        cap *= 2;
      }
      targets.elements[targets.length++] = (target) {
          .id = source->id,
          .min = {INFINITY, INFINITY, INFINITY},
          .max = {-INFINITY, -INFINITY, -INFINITY}
      };
    }
    target *current = &targets.elements[targets.length - 1];
    box b = source->bounding_box;
    current->min[0] = fmin(current->min[0], b.min_x);
    current->min[1] = fmin(current->min[1], b.min_y);
    current->min[2] = fmin(current->min[2], b.min_z);
    current->max[0] = fmax(current->max[0], b.max_x);
    current->max[1] = fmax(current->max[1], b.max_y);
    current->max[2] = fmax(current->max[2], b.max_z);
  }
  for (size_t i = 0; i < targets.length; i++) {
    target *current = &targets.elements[i];
    vector low = new_vector(current->min[0], current->min[1], current->min[2]);
    vector high = new_vector(current->max[0], current->max[1], current->max[2]);
    current->center = multiply(add_vector(low, high), 0.5);
    current->radius = 0.5 * norma(sub_vector(high, low));
  }
  return targets;
}

static double get_cone_height(const target *goal, vector origin) {
  vector to_center = sub_vector(goal->center, origin);
  double sine2 = goal->radius * goal->radius / dot(to_center, to_center);
  return sine2 < 1.0 ? sine2 / (1.0 + sqrt(1.0 - sine2)) : 2.0;
}

static normal sample_target(const target_list *targets, vector origin, double choice, double u, double v) {
  size_t index = (size_t) (choice * targets->length);
  const target *goal = &targets->elements[index < targets->length ? index : targets->length - 1];
  double drop = u * get_cone_height(goal, origin);
  double r = sqrt(drop * (2.0 - drop));
  double theta = 2.0 * M_PI * v;
  normal axis = to_normal(sub_vector(goal->center, origin));
  normal tangent;
  normal bitangent;
  get_basis(axis, &tangent, &bitangent);
  return to_normal(add_vector(add_vector(multiply(tangent, r * cos(theta)), multiply(bitangent, r * sin(theta))),
                              multiply(axis, 1.0 - drop)));
}

static double get_target_density(const target_list *targets, vector origin, normal direction) {
  double density = 0.0;
  for (size_t i = 0; i < targets->length; i++) {
    double height = get_cone_height(&targets->elements[i], origin);
    normal axis = to_normal(sub_vector(targets->elements[i].center, origin));
    if (dot(axis, direction) >= 1.0 - height - 1e-12) {
      density += 1.0 / (2.0 * M_PI * height);
    }
  }
  return density / targets->length;
}

static void store_photon(photon_task *task, const collition *hit, normal incoming, color_RGB power) {
  if (task->length == task->cap) {
    size_t cap = task->cap * 2;
    photon *grown = realloc(task->photons, cap * sizeof(photon));
    if (grown == NULL) {
      fprintf(stderr, "No memory for the caustic photons\n");
      exit(EXIT_FAILURE);
    }
    task->photons = grown;
    task->cap = cap;
  }
  normal side = dot(hit->geometric_normal, incoming) < 0.0 ? hit->geometric_normal
                                                           : multiply(hit->geometric_normal, -1.0);
  task->photons[task->length++] = (photon) {
      .position = {hit->point.x, hit->point.y, hit->point.z},
      .side = {side.x, side.y, side.z},
      .direction = {-incoming.x, -incoming.y, -incoming.z},
      .power = power
  };
}

static void trace_photon(photon_task *task, size_t index, medium_stack *stack) {
  sampler random = new_sampler(mix_bits(task->options.seed ^ 0xCA0571C5ULL), (uint32_t) index);
  double u;
  double v;
  double light_choice = next_sample(&random);
  next_sample_2d(&random, &u, &v);
  light_point start = sample_light_point(task->lights, light_choice, u, v);
  double target_choice = next_sample(&random);
  next_sample_2d(&random, &u, &v);
  normal direction = sample_target(task->targets, start.point, target_choice, u, v);

  double cosine = dot(start.surface_normal, direction);
  cosine = start.is_two_sided ? fabs(cosine) : cosine;
  double density = start.density * get_target_density(task->targets, start.point, direction);
  if (cosine <= 0.0 || density <= 0.0) {
    return;
  }
  color_RGB power = scale_color(start.color, cosine / density / task->options.photons);
  ray pixel_ray = new_ray(start.point, direction);
  stack->length = 1;

  for (size_t crossing = 0; crossing <= task->options.bounces; crossing++) {
    collition hit = get_bvh_collition(task->tree, pixel_ray);
    if (hit.source == NULL || hit.source->material.is_absorbing) {
      return;
    }
    if (!hit.source->material.is_dielectric) {
      if (crossing > 0) {
        store_photon(task, &hit, pixel_ray.direction, power);
      }
      return;
    }

    color_RGB color = hit.source->material.color;
    double strength = fmax(color.red, fmax(color.green, color.blue));
    double roulette = next_sample(&random);
    if (strength <= 0.0) {
      return;
    }
    if (crossing >= MIN_ROULETTE_CROSSINGS) {
      if (roulette >= strength) {
        return;
      }
      color = divide_color(color, strength);
    }
    power = mix_color(power, color);

    scatter surface = new_scatter(&hit, pixel_ray.direction, stack);
    scatter_sample next = sample_scatter(&surface, &random);
    if (next.is_refracted) {
      cross_medium(stack, hit.source);
    }
    pixel_ray = new_ray(hit.point, next.direction);
  }
}

static void *trace_photons(void *thread_data) {
  photon_task *task = thread_data;
  medium_stack stack = {
      .length = 1,
      .elements = allocate(task->options.bounces + 3, sizeof(double)),
      .ids = allocate(task->options.bounces + 3, sizeof(size_t))
  };
  stack.elements[0] = 1.0;
  for (size_t i = task->start; i < task->end; i++) {
    trace_photon(task, i, &stack);
  }
  free(stack.elements);
  free(stack.ids);
  return NULL;
}

static void get_cell(const double position[3], double size, int64_t cell[3]) {
  for (size_t i = 0; i < 3; i++) {
    cell[i] = (int64_t) floor(position[i] / size);
  }
}

static size_t get_bucket(const int64_t cell[3], size_t mask) {
  uint64_t key = (uint64_t) cell[0] * 73856093ULL ^ (uint64_t) cell[1] * 19349663ULL ^ (uint64_t) cell[2] * 83492791ULL;
  return (size_t) mix_bits(key) & mask;
}

static void index_photons(caustic_map *map, const photon_task *tasks, size_t number_of_tasks) {
  size_t buckets = 1024;
  while (buckets < map->length) {
    buckets *= 2;
  }
  map->mask = buckets - 1;
  map->starts = allocate(buckets + 2, sizeof(size_t));
  map->photons = allocate(map->length, sizeof(photon));
  int64_t cell[3];
  for (size_t i = 0; i < number_of_tasks; i++) {
    for (size_t j = 0; j < tasks[i].length; j++) {
      get_cell(tasks[i].photons[j].position, 2.0 * map->radius, cell);
      map->starts[get_bucket(cell, map->mask) + 2]++;
    }
  }
  for (size_t i = 2; i < buckets + 2; i++) {
    map->starts[i] += map->starts[i - 1];
  }
  for (size_t i = 0; i < number_of_tasks; i++) {
    for (size_t j = 0; j < tasks[i].length; j++) {
      get_cell(tasks[i].photons[j].position, 2.0 * map->radius, cell);
      map->photons[map->starts[get_bucket(cell, map->mask) + 1]++] = tasks[i].photons[j];
    }
  }
}

caustic_map new_caustic_map(const bvh_tree *tree, const light_set *lights, caustic_options options) {
  caustic_map map = {.length = 0, .photons = NULL, .starts = NULL, .radius = options.radius};
  if (options.photons == 0 || lights->objects.length == 0) {
    return map;
  }
  target_list targets = new_target_list(tree);
  if (targets.length == 0) {
    free(targets.elements);
    return map;
  }
  if (map.radius <= 0.0) {
    for (size_t i = 0; i < targets.length; i++) {
      map.radius = fmax(map.radius, RADIUS_RATIO * targets.elements[i].radius);
    }
  }

  photon_task *tasks = allocate(options.threads, sizeof(photon_task));
  pthread_t *threads = allocate(options.threads, sizeof(pthread_t));
  bool *is_started = allocate(options.threads, sizeof(bool));
  for (size_t i = 0; i < options.threads; i++) {
    tasks[i] = (photon_task) {
        .tree = tree,
        .lights = lights,
        .targets = &targets,
        .options = options,
        .start = options.photons * i / options.threads,
        .end = options.photons * (i + 1) / options.threads,
        .length = 0,
        .cap = 1024,
        .photons = allocate(1024, sizeof(photon))
    };
    is_started[i] = pthread_create(&threads[i], NULL, trace_photons, &tasks[i]) == 0;
    if (!is_started[i]) {
      trace_photons(&tasks[i]);
    }
  }
  for (size_t i = 0; i < options.threads; i++) {
    if (is_started[i]) {
      pthread_join(threads[i], NULL);
    }
    map.length += tasks[i].length;
  }

  index_photons(&map, tasks, options.threads);
  for (size_t i = 0; i < options.threads; i++) {
    free(tasks[i].photons);
  }
  free(tasks);
  free(threads);
  free(is_started);
  free(targets.elements);
  return map;
}

void free_caustic_map(caustic_map *map) {
  free(map->photons);
  free(map->starts);
}

color_RGB get_caustic_light(const caustic_map *restrict map, vector point, const scatter *restrict surface) {
  normal side = surface->geometric_normal;
  color_RGB total = new_color_RGB(0.0, 0.0, 0.0);
  if (map->length == 0) {
    return total;
  }
  double size = 2.0 * map->radius;
  double radius2 = map->radius * map->radius;
  double corner[3] = {point.x - map->radius, point.y - map->radius, point.z - map->radius};
  int64_t first[3];
  get_cell(corner, size, first);
  for (size_t i = 0; i < 8; i++) {
    int64_t cell[3] = {first[0] + (int64_t) (i & 1), first[1] + (int64_t) ((i >> 1) & 1),
                       first[2] + (int64_t) ((i >> 2) & 1)};
    size_t bucket = get_bucket(cell, map->mask);
    for (size_t j = map->starts[bucket]; j < map->starts[bucket + 1]; j++) {
      const photon *current = &map->photons[j];
      double x = current->position[0] - point.x;
      double y = current->position[1] - point.y;
      double z = current->position[2] - point.z;
      double distance2 = x * x + y * y + z * z;
      if (distance2 >= radius2 ||
          current->side[0] * side.x + current->side[1] * side.y + current->side[2] * side.z < MIN_ALIGNMENT) {
        continue;
      }
      int64_t owner[3];
      get_cell(current->position, size, owner);
      if (owner[0] == cell[0] && owner[1] == cell[1] && owner[2] == cell[2]) {
        normal incoming = {
            .x = current->direction[0], .y = current->direction[1], .z = current->direction[2], .w = 0.0
        };
        double cosine = dot(incoming, side);
        if (cosine > MIN_COSINE) {
          double response = get_wide_density(surface, incoming) / cosine;
          total = add_color(total, scale_color(current->power, response * (1.0 - distance2 / radius2)));
        }
      }
    }
  }
  return scale_color(total, 2.0 / (M_PI * radius2));
}
