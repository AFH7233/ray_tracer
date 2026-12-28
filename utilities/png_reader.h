#ifndef _PNG_READER_
#define _PNG_READER_

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "image.h"

bool is_png(char const *const name);
image read_png(char const *const name);

#endif
