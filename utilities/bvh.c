#include "bvh.h"

#define NUMBER_OF_BINS 16
#define MAX_LEAF_SIZE 4
#define MAX_SAH_DEPTH 60
#define STACK_SIZE 128
#define TRAVERSAL_COST 1.0
#define BOX_ROUNDING (1.0 + 1e-14)

typedef struct build_item build_item;
struct build_item {
  double min[3];
  double max[3];
  double center[3];
  object *source;
};

typedef struct bounds bounds;
struct bounds {
  double min[3];
  double max[3];
};

typedef struct stack_entry stack_entry;
struct stack_entry {
  uint32_t node;
  double distance;
};

typedef struct prepared_ray prepared_ray;
struct prepared_ray {
  double origin[3];
  double inverse[3];
};

static void build_node(bvh_tree *root, build_item *items, uint32_t index, size_t start, size_t end, size_t depth);

static bounds empty_bounds(void) {
  return (bounds) {
      .min = {INFINITY, INFINITY, INFINITY},
      .max = {-INFINITY, -INFINITY, -INFINITY}
  };
}

static void grow_bounds(bounds *target, const double min[3], const double max[3]) {
  for (size_t i = 0; i < 3; i++) {
    target->min[i] = min[i] < target->min[i] ? min[i] : target->min[i];
    target->max[i] = max[i] > target->max[i] ? max[i] : target->max[i];
  }
}

static double get_bounds_area(const bounds *target) {
  double x = target->max[0] - target->min[0];
  double y = target->max[1] - target->min[1];
  double z = target->max[2] - target->min[2];
  return x < 0.0 ? 0.0 : x * y + y * z + z * x;
}

bvh_tree *new_bvh_tree(void) {
  bvh_tree *root = malloc(sizeof(bvh_tree));
  if (root == NULL) {
    fprintf(stderr, "No memory for the bvh tree\n");
    exit(EXIT_FAILURE);
  }
  root->objects = new_array();
  root->num_of_nodes = 0;
  root->nodes = NULL;
  root->primitives = NULL;
  return root;
}

void add_object(bvh_tree *root, object *object_3d) {
  array_push(&root->objects, object_3d);
}

void free_bvh_tree(bvh_tree *root) {
  if (root == NULL) {
    return;
  }
  free(root->objects.elements);
  free(root->nodes);
  free(root->primitives);
  free(root);
}

static bvh_primitive to_primitive(object *source) {
  bvh_primitive result = {.source = source};
  if (source->shape == SHAPE_TRIANGLE) {
    face *surface = source->geometry;
    vector a = surface->cloud->vertices[surface->indices_vertex[0]];
    vector ba = sub_vector(surface->cloud->vertices[surface->indices_vertex[1]], a);
    vector ca = sub_vector(surface->cloud->vertices[surface->indices_vertex[2]], a);
    result.vertex_a[0] = a.x;
    result.vertex_a[1] = a.y;
    result.vertex_a[2] = a.z;
    result.edge_ba[0] = ba.x;
    result.edge_ba[1] = ba.y;
    result.edge_ba[2] = ba.z;
    result.edge_ca[0] = ca.x;
    result.edge_ca[1] = ca.y;
    result.edge_ca[2] = ca.z;
  }
  return result;
}

void distribute_bvh(bvh_tree *root) {
  size_t length = root->objects.length;
  if (length == 0) {
    return;
  }
  build_item *items = malloc(length * sizeof(build_item));
  root->nodes = malloc(2 * length * sizeof(bvh_node));
  root->primitives = malloc(length * sizeof(bvh_primitive));
  if (items == NULL || root->nodes == NULL || root->primitives == NULL) {
    fprintf(stderr, "No memory for the bvh tree\n");
    exit(EXIT_FAILURE);
  }

  for (size_t i = 0; i < length; i++) {
    object *source = root->objects.elements[i];
    box b = source->bounding_box;
    items[i] = (build_item) {
        .min = {b.min_x, b.min_y, b.min_z},
        .max = {b.max_x, b.max_y, b.max_z},
        .center = {(b.min_x + b.max_x) / 2.0, (b.min_y + b.max_y) / 2.0, (b.min_z + b.max_z) / 2.0},
        .source = source
    };
  }

  root->num_of_nodes = 1;
  build_node(root, items, 0, 0, length, 0);
  for (size_t i = 0; i < length; i++) {
    root->primitives[i] = to_primitive(items[i].source);
  }
  free(items);
}

static size_t get_bin(double center, double min, double scale) {
  size_t bin = (size_t) ((center - min) * scale);
  return bin < NUMBER_OF_BINS ? bin : NUMBER_OF_BINS - 1;
}

static size_t partition_items(build_item *items, size_t start, size_t end, size_t axis, double min, double scale,
                              size_t cut) {
  size_t middle = start;
  for (size_t i = start; i < end; i++) {
    if (get_bin(items[i].center[axis], min, scale) <= cut) {
      build_item temp = items[i];
      items[i] = items[middle];
      items[middle] = temp;
      middle++;
    }
  }
  return middle;
}

static void build_node(bvh_tree *root, build_item *items, uint32_t index, size_t start, size_t end, size_t depth) {
  size_t length = end - start;
  bounds total = empty_bounds();
  bounds centers = empty_bounds();
  for (size_t i = start; i < end; i++) {
    grow_bounds(&total, items[i].min, items[i].max);
    grow_bounds(&centers, items[i].center, items[i].center);
  }

  bvh_node *node = &root->nodes[index];
  for (size_t i = 0; i < 3; i++) {
    node->min[i] = total.min[i];
    node->max[i] = total.max[i];
  }
  node->first = (uint32_t) start;
  node->length = (uint32_t) length;
  if (length == 1) {
    return;
  }

  double best_cost = INFINITY;
  size_t best_axis = 0;
  size_t best_cut = 0;
  for (size_t axis = 0; axis < 3 && depth < MAX_SAH_DEPTH; axis++) {
    double extent = centers.max[axis] - centers.min[axis];
    double scale = NUMBER_OF_BINS / extent;
    if (!(extent > 0.0) || isinf(scale)) {
      continue;
    }

    bounds bins[NUMBER_OF_BINS];
    size_t counts[NUMBER_OF_BINS] = {0};
    for (size_t i = 0; i < NUMBER_OF_BINS; i++) {
      bins[i] = empty_bounds();
    }
    for (size_t i = start; i < end; i++) {
      size_t bin = get_bin(items[i].center[axis], centers.min[axis], scale);
      counts[bin]++;
      grow_bounds(&bins[bin], items[i].min, items[i].max);
    }

    double right_costs[NUMBER_OF_BINS] = {0.0};
    bounds side = empty_bounds();
    size_t count = 0;
    for (size_t i = NUMBER_OF_BINS - 1; i > 0; i--) {
      grow_bounds(&side, bins[i].min, bins[i].max);
      count += counts[i];
      right_costs[i - 1] = count * get_bounds_area(&side);
    }

    side = empty_bounds();
    count = 0;
    for (size_t i = 0; i < NUMBER_OF_BINS - 1; i++) {
      grow_bounds(&side, bins[i].min, bins[i].max);
      count += counts[i];
      double cost = count * get_bounds_area(&side) + right_costs[i];
      if (count > 0 && count < length && cost < best_cost) {
        best_cost = cost;
        best_axis = axis;
        best_cut = i;
      }
    }
  }

  double area = get_bounds_area(&total);
  if (length <= MAX_LEAF_SIZE && best_cost + TRAVERSAL_COST * area >= length * area) {
    return;
  }

  size_t middle = start + length / 2;
  if (!isinf(best_cost)) {
    double scale = NUMBER_OF_BINS / (centers.max[best_axis] - centers.min[best_axis]);
    middle = partition_items(items, start, end, best_axis, centers.min[best_axis], scale, best_cut);
  }

  uint32_t children = (uint32_t) root->num_of_nodes;
  root->num_of_nodes += 2;
  node->first = children;
  node->length = 0;
  build_node(root, items, children, start, middle, depth + 1);
  build_node(root, items, children + 1, middle, end, depth + 1);
}

static inline double get_box_distance(const bvh_node *restrict node, const prepared_ray *restrict r, double limit) {
  double t1 = (node->min[0] - r->origin[0]) * r->inverse[0];
  double t2 = (node->max[0] - r->origin[0]) * r->inverse[0];
  double t3 = (node->min[1] - r->origin[1]) * r->inverse[1];
  double t4 = (node->max[1] - r->origin[1]) * r->inverse[1];
  double t5 = (node->min[2] - r->origin[2]) * r->inverse[2];
  double t6 = (node->max[2] - r->origin[2]) * r->inverse[2];

  double t_min = fmax(fmax(fmin(t1, t2), fmin(t3, t4)), fmax(fmin(t5, t6), 0.0));
  double t_max = fmin(fmin(fmax(t1, t2), fmax(t3, t4)), fmin(fmax(t5, t6), limit));
  return t_min <= t_max * BOX_ROUNDING ? t_min : INFINITY;
}

static inline double get_primitive_distance(const bvh_primitive *restrict primitive, const ray *pixel_ray) {
  object *source = primitive->source;
  if (source->shape != SHAPE_TRIANGLE) {
    return source->get_geometry_distance(source->geometry, pixel_ray);
  }
  const double *a = primitive->vertex_a;
  const double *ba = primitive->edge_ba;
  const double *ca = primitive->edge_ca;
  return get_triangle_distance((vector) {.x = a[0], .y = a[1], .z = a[2], .w = 1.0},
                               (vector) {.x = ba[0], .y = ba[1], .z = ba[2], .w = 1.0},
                               (vector) {.x = ca[0], .y = ca[1], .z = ca[2], .w = 1.0},
                               pixel_ray);
}

static object *traverse_bvh(const bvh_tree *restrict root, const ray *pixel_ray, double *distance, bool any_hit) {
  if (root->num_of_nodes == 0) {
    return NULL;
  }

  const prepared_ray prepared = {
      .origin = {pixel_ray->origin.x, pixel_ray->origin.y, pixel_ray->origin.z},
      .inverse = {1.0 / pixel_ray->direction.x, 1.0 / pixel_ray->direction.y, 1.0 / pixel_ray->direction.z}
  };
  const bvh_node *nodes = root->nodes;
  object *closest = NULL;
  double limit = *distance;
  stack_entry stack[STACK_SIZE];
  size_t length = 0;
  uint32_t current = 0;
  if (isinf(get_box_distance(&nodes[0], &prepared, limit))) {
    return NULL;
  }

  while (true) {
    const bvh_node *node = &nodes[current];
    if (node->length > 0) {
      for (size_t i = node->first; i < (size_t) node->first + node->length; i++) {
        double t = get_primitive_distance(&root->primitives[i], pixel_ray);
        if (t < limit) {
          limit = t;
          closest = root->primitives[i].source;
          if (any_hit) {
            return closest;
          }
        }
      }
    } else {
      uint32_t near_child = node->first;
      uint32_t far_child = node->first + 1;
      double near_distance = get_box_distance(&nodes[near_child], &prepared, limit);
      double far_distance = get_box_distance(&nodes[far_child], &prepared, limit);
      if (far_distance < near_distance) {
        double temp_distance = near_distance;
        near_distance = far_distance;
        far_distance = temp_distance;
        far_child = near_child;
        near_child = node->first + 1;
      }
      if (!isinf(near_distance)) {
        if (!isinf(far_distance)) {
          stack[length].node = far_child;
          stack[length].distance = far_distance;
          length++;
        }
        current = near_child;
        continue;
      }
    }

    do {
      if (length == 0) {
        *distance = limit;
        return closest;
      }
      length--;
    } while (stack[length].distance > limit);
    current = stack[length].node;
  }
}

collition get_bvh_collition(const bvh_tree *restrict root, ray pixel_ray) {
  double distance = INFINITY;
  object *closest = traverse_bvh(root, &pixel_ray, &distance, false);
  if (closest == NULL) {
    return (collition) {.source = NULL, .distance = INFINITY};
  }
  return get_collition(closest, &pixel_ray, distance);
}

bool is_bvh_occluded(const bvh_tree *restrict root, ray pixel_ray, double distance) {
  return traverse_bvh(root, &pixel_ray, &distance, true) != NULL;
}
