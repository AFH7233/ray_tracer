#ifndef _RANDOM_GENERATOR_
#define _RANDOM_GENERATOR_

#include <stdint.h>

void seed_fast_rand(uint64_t seed);
double fast_rand_double(void);
double fast_rand(double min, double max);

#endif
