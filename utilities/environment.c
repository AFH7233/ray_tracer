#include "environment.h"

#define MIN_CONTRAST 0.5

typedef struct cube_point cube_point;
struct cube_point {
  size_t face;
  double u;
  double v;
};

environment new_environment(color_RGB ambient_color) {
  environment result = {
      .has_images = false,
      .ambient_color = ambient_color,
      .to_scene = identity_matrix,
      .to_camera = identity_matrix,
      .cumulative = NULL
  };
  for (size_t i = 0; i < 256; i++) {
    result.linear[i] = pow(i / 255.0, GAMMA);
  }
  return result;
}

void load_environment_faces(environment *surroundings, char *const paths[NUMBER_OF_FACES]) {
  for (size_t i = 0; i < NUMBER_OF_FACES; i++) {
    printf("Loading environment map %zu: %s\n", i, paths[i]);
    surroundings->faces[i] = read_image(paths[i]);
  }
  surroundings->has_images = true;
}

void load_environment_cross(environment *surroundings, char const *const path) {
  static const size_t columns[NUMBER_OF_FACES] = {2, 0, 1, 1, 1, 3};
  static const size_t rows[NUMBER_OF_FACES] = {1, 1, 0, 2, 1, 1};
  printf("Loading environment cross: %s\n", path);
  image cross_image = read_image(path);
  size_t side = cross_image.width / 4;
  if (side == 0 || cross_image.width != side * 4 || cross_image.height != side * 3) {
    fprintf(stderr, "The environment cross %s must have 4x3 square faces\n", path);
    exit(EXIT_FAILURE);
  }
  for (size_t i = 0; i < NUMBER_OF_FACES; i++) {
    surroundings->faces[i] = new_image(side, side);
    for (size_t y = 0; y < side; y++) {
      for (size_t x = 0; x < side; x++) {
        put_pixel(surroundings->faces[i], y, x, get_pixel(cross_image, rows[i] * side + y, columns[i] * side + x));
      }
    }
  }
  free_image(cross_image);
  surroundings->has_images = true;
}

void free_environment(environment *surroundings) {
  if (surroundings->has_images) {
    for (size_t i = 0; i < NUMBER_OF_FACES; i++) {
      free_image(surroundings->faces[i]);
    }
  }
  free(surroundings->cumulative);
}

static cube_point to_cube_point(vector d) {
  double abs_x = fabs(d.x);
  double abs_y = fabs(d.y);
  double abs_z = fabs(d.z);
  cube_point result;
  double u;
  double v;
  double axis;

  if (abs_x >= abs_y && abs_x >= abs_z) {
    axis = abs_x;
    result.face = d.x > 0.0 ? 0 : 1;
    u = d.x > 0.0 ? -d.z : d.z;
    v = -d.y;
  } else if (abs_y >= abs_z) {
    axis = abs_y;
    result.face = d.y > 0.0 ? 2 : 3;
    u = d.x;
    v = d.y > 0.0 ? d.z : -d.z;
  } else {
    axis = abs_z;
    result.face = d.z > 0.0 ? 4 : 5;
    u = d.z > 0.0 ? d.x : -d.x;
    v = -d.y;
  }
  result.u = u / axis;
  result.v = v / axis;
  return result;
}

static normal to_direction(cube_point point) {
  double u = point.u;
  double v = point.v;
  switch (point.face) {
    case 0:return new_normal(1.0, -v, -u);
    case 1:return new_normal(-1.0, -v, u);
    case 2:return new_normal(u, 1.0, v);
    case 3:return new_normal(u, -1.0, -v);
    case 4:return new_normal(u, -v, 1.0);
    default:return new_normal(-u, -v, -1.0);
  }
}

static color_RGB get_texel(const environment *restrict surroundings, size_t face, size_t y, size_t x) {
  pixel_color pixel = get_pixel(surroundings->faces[face], y, x);
  return new_color_RGB(surroundings->linear[pixel.red], surroundings->linear[pixel.green],
                       surroundings->linear[pixel.blue]);
}

static color_RGB blend(color_RGB a, color_RGB b, double k) {
  return add_color(scale_color(a, 1.0 - k), scale_color(b, k));
}

color_RGB get_environment_color(const environment *restrict surroundings, normal direction) {
  if (!surroundings->has_images) {
    return surroundings->ambient_color;
  }
  cube_point point = to_cube_point(transform(surroundings->to_scene, direction));
  const image *face = &surroundings->faces[point.face];
  double x = 0.5 * (point.u + 1.0) * face->width - 0.5;
  double y = 0.5 * (point.v + 1.0) * face->height - 0.5;
  x = fmin(fmax(x, 0.0), face->width - 1.0);
  y = fmin(fmax(y, 0.0), face->height - 1.0);
  size_t left = (size_t) x;
  size_t top = (size_t) y;
  size_t right = left + 1 < face->width ? left + 1 : left;
  size_t bottom = top + 1 < face->height ? top + 1 : top;

  color_RGB upper = blend(get_texel(surroundings, point.face, top, left),
                          get_texel(surroundings, point.face, top, right), x - left);
  color_RGB lower = blend(get_texel(surroundings, point.face, bottom, left),
                          get_texel(surroundings, point.face, bottom, right), x - left);
  return blend(upper, lower, y - top);
}

static double get_cell_brightness(const environment *restrict surroundings, size_t face, size_t row, size_t column) {
  const image *source = &surroundings->faces[face];
  size_t start_x = column * source->width / CELLS_PER_SIDE;
  size_t start_y = row * source->height / CELLS_PER_SIDE;
  size_t end_x = (column + 1) * source->width / CELLS_PER_SIDE;
  size_t end_y = (row + 1) * source->height / CELLS_PER_SIDE;
  end_x = end_x > start_x ? end_x : start_x + 1;
  end_y = end_y > start_y ? end_y : start_y + 1;

  double total = 0.0;
  for (size_t y = start_y; y < end_y; y++) {
    for (size_t x = start_x; x < end_x; x++) {
      color_RGB color = get_texel(surroundings, face, y, x);
      total += color.red + color.green + color.blue;
    }
  }
  return total / (double) ((end_x - start_x) * (end_y - start_y));
}

static double get_solid_angle_ratio(double u, double v) {
  double square = 1.0 + u * u + v * v;
  return square * sqrt(square);
}

void prepare_environment(environment *surroundings, matrix look_at) {
  surroundings->to_camera = look_at;
  for (size_t i = 0; i < 3; i++) {
    for (size_t j = 0; j < 3; j++) {
      surroundings->to_scene.elements[i][j] = look_at.elements[j][i];
    }
  }
  if (!surroundings->has_images) {
    return;
  }

  double *weights = calloc(NUMBER_OF_CELLS, sizeof(double));
  double *brightness = calloc(NUMBER_OF_CELLS, sizeof(double));
  double total_angle = 0.0;
  double total = 0.0;
  for (size_t i = 0; i < NUMBER_OF_CELLS; i++) {
    size_t row = (i / CELLS_PER_SIDE) % CELLS_PER_SIDE;
    size_t column = i % CELLS_PER_SIDE;
    double u = 2.0 * (column + 0.5) / CELLS_PER_SIDE - 1.0;
    double v = 2.0 * (row + 0.5) / CELLS_PER_SIDE - 1.0;
    weights[i] = 1.0 / get_solid_angle_ratio(u, v);
    brightness[i] = get_cell_brightness(surroundings, i / (CELLS_PER_SIDE * CELLS_PER_SIDE), row, column);
    total_angle += weights[i];
    total += weights[i] * brightness[i];
  }

  double average = total / total_angle;
  double accumulated = 0.0;
  for (size_t i = 0; i < NUMBER_OF_CELLS; i++) {
    accumulated += weights[i] * fmax(0.0, brightness[i] - average);
    weights[i] = accumulated;
  }
  free(brightness);

  if (accumulated <= MIN_CONTRAST * total) {
    free(weights);
    return;
  }
  for (size_t i = 0; i < NUMBER_OF_CELLS; i++) {
    weights[i] /= accumulated;
  }
  surroundings->cumulative = weights;
}

bool can_sample_environment(const environment *restrict surroundings) {
  return surroundings->cumulative != NULL;
}

normal sample_environment(const environment *restrict surroundings, double choice, double u, double v) {
  size_t low = 0;
  size_t high = NUMBER_OF_CELLS - 1;
  while (low < high) {
    size_t middle = (low + high) / 2;
    if (choice < surroundings->cumulative[middle]) {
      high = middle;
    } else {
      low = middle + 1;
    }
  }
  cube_point point = {
      .face = low / (CELLS_PER_SIDE * CELLS_PER_SIDE),
      .u = 2.0 * (low % CELLS_PER_SIDE + u) / CELLS_PER_SIDE - 1.0,
      .v = 2.0 * ((low / CELLS_PER_SIDE) % CELLS_PER_SIDE + v) / CELLS_PER_SIDE - 1.0
  };
  return transform(surroundings->to_camera, to_direction(point));
}

double get_environment_density(const environment *restrict surroundings, normal direction) {
  cube_point point = to_cube_point(transform(surroundings->to_scene, direction));
  size_t column = (size_t) (0.5 * (point.u + 1.0) * CELLS_PER_SIDE);
  size_t row = (size_t) (0.5 * (point.v + 1.0) * CELLS_PER_SIDE);
  column = column < CELLS_PER_SIDE ? column : CELLS_PER_SIDE - 1;
  row = row < CELLS_PER_SIDE ? row : CELLS_PER_SIDE - 1;
  size_t index = (point.face * CELLS_PER_SIDE + row) * CELLS_PER_SIDE + column;
  double previous = index > 0 ? surroundings->cumulative[index - 1] : 0.0;
  double probability = surroundings->cumulative[index] - previous;
  return probability * CELLS_PER_SIDE * CELLS_PER_SIDE / 4.0 * get_solid_angle_ratio(point.u, point.v);
}
