#include "utilities/definitions.h"
#include "utilities/logging.h"
#include "utilities/random_generator.h"
#include "utilities/scene.h"
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <time.h>

#ifndef REGION_SIZE
#define REGION_SIZE 16
#endif

#define RAYS_PER_ROUND 16
#define MIN_ADAPTIVE_RAYS 64
#define MIN_ROULETTE_BOUNCES 3

typedef struct pixel_state pixel_state;
struct pixel_state {
  color_RGB total;
  double mean;
  double deviations;
  size_t rays;
  bool is_noisy;
};

color_RGB render_pixel(ray pixel_ray, const render_job *restrict job,
                       medium_stack *stack, sampler *random);
void *render_regions(void *thread_data);

int main(int argc, char *argv[]) {

  if (argc < 2) {
    fprintf(stderr, "I need a json scene\n");
    exit(EXIT_FAILURE);
  }

  object_array garbage = new_array();
  scene escena = read_scene(argv[1], &garbage);

  size_t width = escena.width;
  size_t height = escena.height;

  // Setup camera
  camera camara = escena.camara;
  vector to = escena.focus;
  matrix look_at = get_look_at(camara, to);
  prepare_environment(&escena.surroundings, look_at);

  // Setup distance
  double aspect = width / (double)height;
  double d =
      sqrt(aspect * aspect + 1.0) / (2.0 * tan(M_PI * camara.fov / 360.0));

  // Setup objects
  bvh_tree *tree = new_bvh_tree();

  list *current = escena.objects;
  while (current != NULL) {
    if (current->value != NULL) {
      object *thing = current->value;
      transform_object(look_at, thing);
      add_object(tree, thing);
    }

    list *visited = current;
    current = current->next;
    free(visited);
  }

  printf("Preparing bvh tree\n");
  distribute_bvh(tree);
  light_set lights =
      new_light_set((object **)tree->objects.elements, tree->objects.length);

  caustic_map caustics =
      new_caustic_map(tree, &lights,
                      (caustic_options){.photons = escena.caustic_photons,
                                        .radius = escena.caustic_radius,
                                        .bounces = escena.bounces,
                                        .threads = escena.threads,
                                        .seed = escena.seed});
  if (caustics.length > 0) {
    printf("Stored caustic photons\t%lu with radius\t%f\n",
           (unsigned long)caustics.length, caustics.radius);
  }

  /// I'll divide the image in squares of REGION_SIZE and the threads will work
  /// on them once one is freed
  size_t regions_width = (width + REGION_SIZE - 1) / REGION_SIZE;
  size_t regions_height = (height + REGION_SIZE - 1) / REGION_SIZE;
  color_RGB *pixels = calloc(width * height, sizeof(color_RGB));
  pthread_t *hilos = calloc(escena.threads, sizeof(pthread_t));
  if (pixels == NULL || hilos == NULL) {
    fprintf(stderr, "No memory for the image\n");
    exit(EXIT_FAILURE);
  }

  render_job job = {
      .rays_per_pixel = escena.rays_per_pixel,
      .width = width,
      .height = height,
      .bounces = escena.bounces,
      .aspect = aspect,
      .distance = d,
      .noise_threshold = escena.noise_threshold,
      .seed = escena.seed,
      .tree = tree,
      .lights = &lights,
      .caustics = &caustics,
      .surroundings = &escena.surroundings,
      .pixels = pixels,
      .regions_width = regions_width,
      .regions_total = regions_width * regions_height,
      .finished_regions = 0,
  };
  atomic_init(&job.next_region, 0);
  atomic_init(&job.traced_rays, 0);
  pthread_mutex_init(&job.progress_lock, NULL);

  printf("Starting rendering\n");
  size_t started = 0;
  while (started < escena.threads &&
         pthread_create(&hilos[started], NULL, render_regions, &job) == 0) {
    started++;
  }
  if (started == 0) {
    render_regions(&job);
  }
  for (size_t i = 0; i < started; i++) {
    pthread_join(hilos[i], NULL);
  }
  printf("\nAverage rays per pixel\t%.1f\n",
         atomic_load(&job.traced_rays) / (double)(width * height));

  image screen = new_image(width, height);
  for (size_t y = 0; y < height; y++) {
    for (size_t x = 0; x < width; x++) {
      put_pixel(screen, y, x, to_pixel_color(pixels[y * width + x]));
    }
  }
  bool is_written = write_bmp(escena.output_path, screen);

  pthread_mutex_destroy(&job.progress_lock);
  free(hilos);
  free(pixels);
  free_image(screen);
  free_caustic_map(&caustics);
  free_light_set(&lights);
  free_bvh_tree(tree);
  free_environment(&escena.surroundings);
  free_array(&garbage);
  return is_written ? EXIT_SUCCESS : EXIT_FAILURE;
}

static double get_tent_offset(double u) {
  return u < 0.5 ? sqrt(2.0 * u) - 1.0 : 1.0 - sqrt(2.0 - 2.0 * u);
}

static void add_ray(const render_job *restrict job, pixel_state *state,
                    size_t x, size_t y, medium_stack *stack) {
  sampler random =
      new_sampler(mix_bits(job->seed) + y * job->width + x, state->rays);
  double u;
  double v;
  next_sample_2d(&random, &u, &v);
  double screen_x = x + 0.5 + get_tent_offset(u);
  double screen_y = y + 0.5 + get_tent_offset(v);
  ray pixel_ray =
      new_ray(origin_vector,
              new_normal(2.0 * screen_x / job->height - job->aspect,
                         1.0 - 2.0 * screen_y / job->height, job->distance));

  stack->length = 1;
  color_RGB color = render_pixel(pixel_ray, job, stack, &random);
  state->total = add_color(state->total, color);
  state->rays++;

  double brightness = (color.red + color.green + color.blue) / 3.0;
  double difference = brightness - state->mean;
  state->mean += difference / state->rays;
  state->deviations += difference * (brightness - state->mean);
}

static bool is_noisy(const pixel_state *state, double threshold) {
  double variance = state->deviations / (state->rays - 1.0);
  return get_visible_error(state->mean, sqrt(variance / state->rays)) >
         threshold;
}

static bool has_noisy_neighbour(const pixel_state *states, size_t width,
                                size_t height, size_t x, size_t y) {
  for (size_t j = y > 0 ? y - 1 : 0; j <= y + 1 && j < height; j++) {
    for (size_t i = x > 0 ? x - 1 : 0; i <= x + 1 && i < width; i++) {
      if (states[j * REGION_SIZE + i].is_noisy) {
        return true;
      }
    }
  }
  return false;
}

static void render_region(render_job *job, size_t region, medium_stack *stack) {
  size_t start_x = (region % job->regions_width) * REGION_SIZE;
  size_t start_y = (region / job->regions_width) * REGION_SIZE;
  size_t width =
      job->width - start_x < REGION_SIZE ? job->width - start_x : REGION_SIZE;
  size_t height =
      job->height - start_y < REGION_SIZE ? job->height - start_y : REGION_SIZE;
  bool is_adaptive = job->noise_threshold > 0.0;
  size_t round_rays = is_adaptive ? MIN_ADAPTIVE_RAYS : job->rays_per_pixel;
  pixel_state states[REGION_SIZE * REGION_SIZE] = {{.rays = 0}};
  bool is_active[REGION_SIZE * REGION_SIZE];
  for (size_t i = 0; i < REGION_SIZE * REGION_SIZE; i++) {
    is_active[i] = true;
  }

  bool is_pending = true;
  while (is_pending) {
    for (size_t y = 0; y < height; y++) {
      for (size_t x = 0; x < width; x++) {
        pixel_state *state = &states[y * REGION_SIZE + x];
        if (!is_active[y * REGION_SIZE + x]) {
          continue;
        }
        for (size_t k = 0; k < round_rays && state->rays < job->rays_per_pixel;
             k++) {
          add_ray(job, state, start_x + x, start_y + y, stack);
        }
        state->is_noisy = is_adaptive && is_noisy(state, job->noise_threshold);
      }
    }

    is_pending = false;
    for (size_t y = 0; y < height; y++) {
      for (size_t x = 0; x < width; x++) {
        size_t index = y * REGION_SIZE + x;
        is_active[index] = states[index].rays < job->rays_per_pixel &&
                           has_noisy_neighbour(states, width, height, x, y);
        is_pending = is_pending || is_active[index];
      }
    }
    round_rays = RAYS_PER_ROUND;
  }

  size_t traced = 0;
  for (size_t y = 0; y < height; y++) {
    for (size_t x = 0; x < width; x++) {
      const pixel_state *state = &states[y * REGION_SIZE + x];
      job->pixels[(start_y + y) * job->width + start_x + x] =
          divide_color(state->total, state->rays);
      traced += state->rays;
    }
  }
  atomic_fetch_add(&job->traced_rays, traced);
}

void *render_regions(void *thread_data) {
  render_job *job = (render_job *)thread_data;
  medium_stack stack = {.length = 1,
                        .elements = calloc(job->bounces + 2, sizeof(double)),
                        .ids = calloc(job->bounces + 2, sizeof(size_t))};
  if (stack.elements == NULL || stack.ids == NULL) {
    fprintf(stderr, "No memory for the thread\n");
    exit(EXIT_FAILURE);
  }
  stack.elements[0] = 1.0;

  size_t region = atomic_fetch_add(&job->next_region, 1);
  while (region < job->regions_total) {
    render_region(job, region, &stack);
    pthread_mutex_lock(&job->progress_lock);
    job->finished_regions++;
    printf("\rFinished rendering\t%lu regions of\t%lu\t",
           (unsigned long)job->finished_regions,
           (unsigned long)job->regions_total);
    fflush(stdout);
    pthread_mutex_unlock(&job->progress_lock);
    region = atomic_fetch_add(&job->next_region, 1);
  }

  free(stack.ids);
  free(stack.elements);
  return NULL;
}

static double get_power_weight(double chosen, double other) {
  double chosen2 = chosen * chosen;
  return chosen2 / (chosen2 + other * other);
}

static double get_environment_share(const render_job *restrict job) {
  if (!can_sample_environment(job->surroundings)) {
    return 0.0;
  }
  return job->lights->objects.length > 0 ? 0.5 : 1.0;
}

static color_RGB get_direct_light(const render_job *restrict job,
                                  const scatter *restrict surface, vector point,
                                  double environment_share, bool is_caustic,
                                  sampler *random) {
  color_RGB black = new_color_RGB(0.0, 0.0, 0.0);
  double choice = next_sample(random);
  double u;
  double v;
  next_sample_2d(random, &u, &v);

  light_sample light;
  if (choice < environment_share) {
    light.direction = sample_environment(job->surroundings,
                                         choice / environment_share, u, v);
    light.distance = INFINITY;
    light.density =
        environment_share *
        get_environment_density(job->surroundings, light.direction);
    light.color = get_environment_color(job->surroundings, light.direction);
  } else if (is_caustic) {
    return black;
  } else {
    light =
        sample_light(job->lights, point,
                     (choice - environment_share) / (1.0 - environment_share),
                     u, v);
    light.density *= 1.0 - environment_share;
  }

  if (!(light.density > 0.0)) {
    return black;
  }
  double scatter_density = get_scatter_density(surface, light.direction);
  if (scatter_density <= 0.0 ||
      is_bvh_occluded(job->tree, new_ray(point, light.direction),
                      light.distance - ERROR)) {
    return black;
  }
  return scale_color(light.color,
                     get_power_weight(light.density, scatter_density) *
                         scatter_density / light.density);
}

color_RGB render_pixel(ray pixel_ray, const render_job *restrict job,
                       medium_stack *stack, sampler *random) {
  double environment_share = get_environment_share(job);
  bool has_direct_light =
      environment_share > 0.0 || job->lights->objects.length > 0;
  color_RGB result = new_color_RGB(0.0, 0.0, 0.0);
  color_RGB throughput = new_color_RGB(1.0, 1.0, 1.0);
  double density = 0.0;
  bool has_caustics = job->caustics->length > 0;
  bool is_from_wide = false;
  bool is_caustic = false;

  for (size_t bounce = 0;; bounce++) {
    collition hit = get_bvh_collition(job->tree, pixel_ray);

    if (hit.source == NULL) {
      double weight = 1.0;
      if (density > 0.0 && environment_share > 0.0) {
        weight = get_power_weight(
            density, environment_share *
                         get_environment_density(job->surroundings,
                                                 pixel_ray.direction));
      }
      color_RGB incoming =
          get_environment_color(job->surroundings, pixel_ray.direction);
      return add_color(result,
                       scale_color(mix_color(throughput, incoming), weight));
    }

    const properties *material = &hit.source->material;
    if (material->emmitance > 0.0 && !is_caustic) {
      double weight = 1.0;
      if (density > 0.0) {
        weight = get_power_weight(
            density,
            (1.0 - environment_share) *
                get_light_density(&hit, pixel_ray.origin, pixel_ray.direction));
      }
      color_RGB emmitance = get_emitted_color(hit.source);
      result = add_color(result,
                         scale_color(mix_color(throughput, emmitance), weight));
    }

    if (material->is_absorbing || bounce >= job->bounces) {
      return result;
    }

    throughput = mix_color(throughput, material->color);
    double strength =
        fmax(throughput.red, fmax(throughput.green, throughput.blue));
    double roulette = next_sample(random);
    if (strength <= 0.0) {
      return result;
    }
    if (bounce >= MIN_ROULETTE_BOUNCES && strength < 1.0) {
      if (roulette >= strength) {
        return result;
      }
      throughput = divide_color(throughput, strength);
    }

    scatter surface = new_scatter(&hit, pixel_ray.direction, stack);
    is_caustic = has_caustics && is_from_wide && material->is_dielectric;
    if (has_caustics && !material->is_dielectric) {
      color_RGB caustic =
          get_caustic_light(job->caustics, hit.point, &surface);
      result = add_color(result, mix_color(throughput, caustic));
    }
    if (has_direct_light && !is_scatter_sharp(&surface)) {
      color_RGB direct = get_direct_light(job, &surface, hit.point,
                                          environment_share, is_caustic, random);
      result = add_color(result, mix_color(throughput, direct));
    }

    scatter_sample next = sample_scatter(&surface, random);
    if (next.is_refracted) {
      cross_medium(stack, hit.source);
    }
    is_from_wide = material->is_dielectric ? is_from_wide : next.is_wide;
    density = next.density;
    pixel_ray = new_ray(hit.point, next.direction);
  }
}
