#ifndef _BVH_
#define _BVH_

/*
    Bounding volume hirearchy class, is a tree that make faster to find a collision between
    an object and a ray
*/

#include <stdbool.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <tgmath.h>
#include <float.h>
#include "geometric/algebra.h"
#include "geometric/box.h"
#include "object.h"
#include "geometric/polygon.h"
#include "dynamic_array.h"

typedef struct bvh_node bvh_node;
struct bvh_node {
  double min[3];
  double max[3];
  uint32_t first;
  uint32_t length;
};

typedef struct bvh_primitive bvh_primitive;
struct bvh_primitive {
  double vertex_a[3];
  double edge_ba[3];
  double edge_ca[3];
  object *source;
};

typedef struct bvh_tree bvh_tree;
struct bvh_tree {
  object_array objects;
  size_t num_of_nodes;
  bvh_node *nodes;
  bvh_primitive *primitives;
};

bvh_tree *new_bvh_tree(void);
void add_object(bvh_tree *root, object *object_3d);
void free_bvh_tree(bvh_tree *root);
void distribute_bvh(bvh_tree *root);
collition get_bvh_collition(const bvh_tree *restrict root, ray pixel_ray);
bool is_bvh_occluded(const bvh_tree *restrict root, ray pixel_ray, double distance);

#endif
