#ifndef _SAMPLER_
#define _SAMPLER_

#include <stdint.h>

typedef struct sampler sampler;
struct sampler {
  uint32_t reversed_index;
  uint32_t seed;
};

static inline uint64_t mix_bits(uint64_t x) {
  x += 0x9E3779B97F4A7C15ULL;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
  return x ^ (x >> 31);
}

static inline uint32_t reverse_bits(uint32_t x) {
  x = ((x & 0x55555555U) << 1) | ((x >> 1) & 0x55555555U);
  x = ((x & 0x33333333U) << 2) | ((x >> 2) & 0x33333333U);
  x = ((x & 0x0F0F0F0FU) << 4) | ((x >> 4) & 0x0F0F0F0FU);
  x = ((x & 0x00FF00FFU) << 8) | ((x >> 8) & 0x00FF00FFU);
  return (x << 16) | (x >> 16);
}

static inline uint32_t scramble_reversed(uint32_t x, uint32_t seed) {
  x += seed;
  x ^= x * 0x6C50B47CU;
  x ^= x * 0xB82F1E52U;
  x ^= x * 0xC7AFE638U;
  x ^= x * 0x8D22F6E6U;
  return x;
}

static inline uint32_t sobol_second_dimension(uint32_t reversed_index) {
  uint32_t x = reversed_index;
  x ^= x << 16;
  x ^= (x & 0x00FF00FFU) << 8;
  x ^= (x & 0x0F0F0F0FU) << 4;
  x ^= (x & 0x33333333U) << 2;
  x ^= (x & 0x55555555U) << 1;
  return x;
}

static inline sampler new_sampler(uint64_t pixel_seed, uint32_t index) {
  sampler result = {.reversed_index = reverse_bits(index), .seed = (uint32_t) mix_bits(pixel_seed)};
  return result;
}

static inline void next_sample_2d(sampler *source, double *u, double *v) {
  source->seed = source->seed * 0x915F77F5U + 0x93D765DDU;
  uint64_t seeds = mix_bits(source->seed);
  uint32_t shuffled = scramble_reversed(source->reversed_index, (uint32_t) seeds);
  uint32_t x = reverse_bits(shuffled);
  uint32_t y = reverse_bits(sobol_second_dimension(shuffled));
  *u = reverse_bits(scramble_reversed(x, (uint32_t) (seeds >> 32))) * 0x1.0p-32;
  *v = reverse_bits(scramble_reversed(y, (uint32_t) mix_bits(seeds))) * 0x1.0p-32;
}

static inline double next_sample(sampler *source) {
  source->seed = source->seed * 0x915F77F5U + 0x93D765DDU;
  uint64_t seeds = mix_bits(source->seed);
  uint32_t x = reverse_bits(scramble_reversed(source->reversed_index, (uint32_t) seeds));
  return reverse_bits(scramble_reversed(x, (uint32_t) (seeds >> 32))) * 0x1.0p-32;
}

#endif
