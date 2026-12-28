#ifndef _ENVIRONMENT_
#define _ENVIRONMENT_

#include <stdbool.h>
#include <stdlib.h>
#include "geometric/algebra.h"
#include "color.h"
#include "image.h"

#define NUMBER_OF_FACES 6
#define CELLS_PER_SIDE 64
#define NUMBER_OF_CELLS (NUMBER_OF_FACES * CELLS_PER_SIDE * CELLS_PER_SIDE)

typedef struct environment environment;
struct environment {
  bool has_images;
  color_RGB ambient_color;
  image faces[NUMBER_OF_FACES];
  double linear[256];
  matrix to_scene;
  matrix to_camera;
  double *cumulative;
};

environment new_environment(color_RGB ambient_color);
void load_environment_faces(environment *surroundings, char *const paths[NUMBER_OF_FACES]);
void load_environment_cross(environment *surroundings, char const *const path);
void prepare_environment(environment *surroundings, matrix look_at);
void free_environment(environment *surroundings);
color_RGB get_environment_color(const environment *restrict surroundings, normal direction);
bool can_sample_environment(const environment *restrict surroundings);
normal sample_environment(const environment *restrict surroundings, double choice, double u, double v);
double get_environment_density(const environment *restrict surroundings, normal direction);

#endif
