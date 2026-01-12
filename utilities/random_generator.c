#include "random_generator.h"
// #include <threads.h> - Not available on MacOS, using _Thread_local keyword
// directly

_Thread_local uint64_t x_state = 0;

/* The state must be seeded so that it is not everywhere zero. */
void seed_fast_rand(uint64_t seed) { x_state = seed; }

uint64_t xorshift64(void) {
  uint64_t x = x_state;
  x ^= x << 13;
  x ^= x >> 7;
  x ^= x << 17;
  return x_state = x;
}

// Returns a double in [0, 1)
double fast_rand_double(void) {
  /*
    A standard trick to generate a double in [0,1) from a 64-bit integer
    is to take the top 53 bits (mantissa of double) and divide by 2^53.
  */
  // 0x3FF6000000000000 is 1.0 in double representation (not quite, usually done
  // via multiplication) Simpler: xorshift64() is uniformly distributed.
  // (xorshift64() >> 11) * (1.0 / 9007199254740992.0)
  // 9007199254740992.0 is 2^53

  return (xorshift64() >> 11) * 0x1.0p-53;
}

double fast_rand(double min, double max) {
  return min + (max - min) * fast_rand_double();
}
