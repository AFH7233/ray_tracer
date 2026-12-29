#ifndef _MATERIAL_
#define _MATERIAL_

#include <stdbool.h>
#include <stdlib.h>
#include "geometric/algebra.h"
#include "object.h"
#include "sampler.h"

typedef struct medium_stack medium_stack;
struct medium_stack {
  size_t length;
  size_t *ids;
  double *elements;
};

typedef struct cone cone;
struct cone {
  double weight;
  normal axis;
  double height;
  bool is_sharp;
};

typedef struct scatter scatter;
struct scatter {
  normal shading_normal;
  normal geometric_normal;
  double diffuse_weight;
  cone reflected;
  cone refracted;
};

typedef struct scatter_sample scatter_sample;
struct scatter_sample {
  normal direction;
  double density;
  bool is_sharp;
  bool is_refracted;
  bool is_wide;
};

scatter new_scatter(const collition *hit, normal incoming, const medium_stack *stack);
scatter_sample sample_scatter(const scatter *restrict surface, sampler *random);
double get_scatter_density(const scatter *restrict surface, normal direction);
double get_wide_density(const scatter *restrict surface, normal direction);
bool is_scatter_sharp(const scatter *restrict surface);
void cross_medium(medium_stack *stack, const object *source);

#endif
