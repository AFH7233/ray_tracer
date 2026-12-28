#include "png_reader.h"

#define SIGNATURE_SIZE 8
#define MAX_CODE_LENGTH 15
#define MAX_SIDE 32768
#define NUMBER_OF_LITERALS 288
#define NUMBER_OF_DISTANCES 32

static const unsigned char signature[SIGNATURE_SIZE] = {137, 'P', 'N', 'G', 13, 10, 26, 10};

typedef struct bit_reader bit_reader;
struct bit_reader {
  const unsigned char *data;
  size_t length;
  size_t position;
  uint64_t buffer;
  unsigned available;
};

typedef struct huffman_table huffman_table;
struct huffman_table {
  unsigned bits;
  uint16_t entries[1 << MAX_CODE_LENGTH];
};

typedef struct png_header png_header;
struct png_header {
  size_t width;
  size_t height;
  unsigned depth;
  unsigned color_type;
  unsigned channels;
  bool is_interlaced;
};

typedef struct png_pass png_pass;
struct png_pass {
  size_t start_x;
  size_t start_y;
  size_t step_x;
  size_t step_y;
};

static const png_pass whole_pass[1] = {{0, 0, 1, 1}};
static const png_pass interlaced_passes[7] = {
    {0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4}, {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}
};

static void fail(char const *const name, char const *const reason) {
  fprintf(stderr, "Cannot read PNG file %s: %s\n", name, reason);
  exit(EXIT_FAILURE);
}

static uint32_t read_big_endian(const unsigned char *data) {
  return ((uint32_t) data[0] << 24) | ((uint32_t) data[1] << 16) | ((uint32_t) data[2] << 8) | (uint32_t) data[3];
}

static uint32_t get_crc(const unsigned char *data, size_t length) {
  uint32_t table[256];
  for (uint32_t i = 0; i < 256; i++) {
    uint32_t value = i;
    for (size_t j = 0; j < 8; j++) {
      value = (value & 1) ? 0xEDB88320U ^ (value >> 1) : value >> 1;
    }
    table[i] = value;
  }
  uint32_t crc = 0xFFFFFFFFU;
  for (size_t i = 0; i < length; i++) {
    crc = table[(crc ^ data[i]) & 255] ^ (crc >> 8);
  }
  return crc ^ 0xFFFFFFFFU;
}

static void refill(bit_reader *reader) {
  while (reader->available <= 56) {
    uint64_t byte = reader->position < reader->length ? reader->data[reader->position] : 0;
    reader->position++;
    reader->buffer |= byte << reader->available;
    reader->available += 8;
  }
}

static unsigned read_bits(bit_reader *reader, unsigned count) {
  refill(reader);
  unsigned result = (unsigned) (reader->buffer & ((1ULL << count) - 1));
  reader->buffer >>= count;
  reader->available -= count;
  return result;
}

static bool is_exhausted(const bit_reader *reader) {
  return reader->position - reader->available / 8 > reader->length;
}

static bool build_table(huffman_table *table, const unsigned char *lengths, size_t count) {
  size_t counts[MAX_CODE_LENGTH + 1] = {0};
  for (size_t i = 0; i < count; i++) {
    counts[lengths[i]]++;
  }
  counts[0] = 0;

  table->bits = 1;
  unsigned next_code[MAX_CODE_LENGTH + 2] = {0};
  long left = 1;
  for (unsigned i = 1; i <= MAX_CODE_LENGTH; i++) {
    left = left * 2 - (long) counts[i];
    if (left < 0) {
      return false;
    }
    next_code[i + 1] = (next_code[i] + (unsigned) counts[i]) << 1;
    if (counts[i] > 0) {
      table->bits = i;
    }
  }

  size_t size = (size_t) 1 << table->bits;
  memset(table->entries, 0, size * sizeof(uint16_t));
  for (size_t symbol = 0; symbol < count; symbol++) {
    unsigned length = lengths[symbol];
    if (length == 0) {
      continue;
    }
    unsigned code = next_code[length]++;
    unsigned reversed = 0;
    for (unsigned i = 0; i < length; i++) {
      reversed |= ((code >> i) & 1) << (length - 1 - i);
    }
    for (size_t i = reversed; i < size; i += (size_t) 1 << length) {
      table->entries[i] = (uint16_t) ((symbol << 4) | length);
    }
  }
  return true;
}

static int read_symbol(bit_reader *reader, const huffman_table *table) {
  refill(reader);
  unsigned entry = table->entries[reader->buffer & (((uint64_t) 1 << table->bits) - 1)];
  unsigned length = entry & 15;
  if (length == 0) {
    return -1;
  }
  reader->buffer >>= length;
  reader->available -= length;
  return (int) (entry >> 4);
}

static bool read_fixed_tables(huffman_table *literals, huffman_table *distances) {
  unsigned char lengths[NUMBER_OF_LITERALS];
  for (size_t i = 0; i < NUMBER_OF_LITERALS; i++) {
    lengths[i] = i < 144 ? 8 : (i < 256 ? 9 : (i < 280 ? 7 : 8));
  }
  bool is_valid = build_table(literals, lengths, NUMBER_OF_LITERALS);
  memset(lengths, 5, NUMBER_OF_DISTANCES);
  return build_table(distances, lengths, NUMBER_OF_DISTANCES) && is_valid;
}

static bool read_dynamic_tables(bit_reader *reader, huffman_table *literals, huffman_table *distances) {
  static const unsigned char order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  size_t literal_count = read_bits(reader, 5) + 257;
  size_t distance_count = read_bits(reader, 5) + 1;
  size_t code_count = read_bits(reader, 4) + 4;
  if (literal_count > 286 || distance_count > 30) {
    return false;
  }

  unsigned char lengths[NUMBER_OF_LITERALS + NUMBER_OF_DISTANCES] = {0};
  for (size_t i = 0; i < code_count; i++) {
    lengths[order[i]] = (unsigned char) read_bits(reader, 3);
  }
  if (!build_table(literals, lengths, 19)) {
    return false;
  }

  memset(lengths, 0, sizeof(lengths));
  size_t index = 0;
  while (index < literal_count + distance_count) {
    int symbol = read_symbol(reader, literals);
    if (symbol < 0) {
      return false;
    }
    if (symbol < 16) {
      lengths[index++] = (unsigned char) symbol;
      continue;
    }
    unsigned char value = 0;
    size_t repeat;
    if (symbol == 16) {
      if (index == 0) {
        return false;
      }
      value = lengths[index - 1];
      repeat = 3 + read_bits(reader, 2);
    } else if (symbol == 17) {
      repeat = 3 + read_bits(reader, 3);
    } else {
      repeat = 11 + read_bits(reader, 7);
    }
    if (index + repeat > literal_count + distance_count) {
      return false;
    }
    memset(&lengths[index], value, repeat);
    index += repeat;
  }
  return build_table(literals, lengths, literal_count) &&
      build_table(distances, &lengths[literal_count], distance_count);
}

static bool inflate_block(bit_reader *reader, const huffman_table *literals, const huffman_table *distances,
                          unsigned char *output, size_t output_length, size_t *written) {
  static const uint16_t length_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27,
                                           31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static const unsigned char length_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const uint16_t distance_base[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
                                             193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
                                             6145, 8193, 12289, 16385, 24577};
  size_t position = *written;
  while (true) {
    int symbol = read_symbol(reader, literals);
    if (symbol < 0 || symbol > 285 || is_exhausted(reader)) {
      return false;
    }
    if (symbol == 256) {
      *written = position;
      return true;
    }
    if (symbol < 256) {
      if (position >= output_length) {
        return false;
      }
      output[position++] = (unsigned char) symbol;
      continue;
    }

    size_t length = length_base[symbol - 257] + read_bits(reader, length_extra[symbol - 257]);
    int distance_symbol = read_symbol(reader, distances);
    if (distance_symbol < 0 || distance_symbol > 29) {
      return false;
    }
    unsigned extra = distance_symbol < 2 ? 0 : (unsigned) distance_symbol / 2 - 1;
    size_t distance = distance_base[distance_symbol] + read_bits(reader, extra);
    if (distance > position || length > output_length - position) {
      return false;
    }
    for (size_t i = 0; i < length; i++) {
      output[position] = output[position - distance];
      position++;
    }
  }
}

static bool inflate_stored(bit_reader *reader, unsigned char *output, size_t output_length, size_t *written) {
  read_bits(reader, reader->available % 8);
  size_t length = read_bits(reader, 16);
  size_t complement = read_bits(reader, 16);
  if ((length ^ complement) != 0xFFFF || length > output_length - *written) {
    return false;
  }
  for (size_t i = 0; i < length; i++) {
    output[*written] = (unsigned char) read_bits(reader, 8);
    *written += 1;
  }
  return !is_exhausted(reader);
}

static bool inflate_zlib(const unsigned char *data, size_t length, unsigned char *output, size_t output_length) {
  if (length < 2 || (data[0] & 15) != 8 || (data[1] & 32) != 0 || (data[0] * 256 + data[1]) % 31 != 0) {
    return false;
  }
  bit_reader reader = {.data = data, .length = length, .position = 2};
  huffman_table *tables = malloc(2 * sizeof(huffman_table));
  if (tables == NULL) {
    return false;
  }
  size_t written = 0;
  bool is_valid = true;
  bool is_last = false;
  while (is_valid && !is_last) {
    is_last = read_bits(&reader, 1) == 1;
    unsigned type = read_bits(&reader, 2);
    if (type == 0) {
      is_valid = inflate_stored(&reader, output, output_length, &written);
    } else if (type == 3) {
      is_valid = false;
    } else {
      is_valid = type == 1 ? read_fixed_tables(&tables[0], &tables[1])
                           : read_dynamic_tables(&reader, &tables[0], &tables[1]);
      is_valid = is_valid && inflate_block(&reader, &tables[0], &tables[1], output, output_length, &written);
    }
  }
  free(tables);
  return is_valid && written == output_length;
}

static size_t get_pass_side(size_t side, size_t start, size_t step) {
  return side > start ? (side - start + step - 1) / step : 0;
}

static size_t get_row_size(const png_header *header, size_t width) {
  return (width * header->channels * header->depth + 7) / 8;
}

static unsigned char get_paeth(int a, int b, int c) {
  int p = a + b - c;
  int pa = abs(p - a);
  int pb = abs(p - b);
  int pc = abs(p - c);
  if (pa <= pb && pa <= pc) {
    return (unsigned char) a;
  }
  return (unsigned char) (pb <= pc ? b : c);
}

static bool unfilter_row(unsigned char *row, const unsigned char *previous, size_t size, size_t pixel_size,
                         unsigned filter) {
  if (filter > 4) {
    return false;
  }
  for (size_t i = 0; i < size && filter > 0; i++) {
    int a = i >= pixel_size ? row[i - pixel_size] : 0;
    int b = previous != NULL ? previous[i] : 0;
    int c = previous != NULL && i >= pixel_size ? previous[i - pixel_size] : 0;
    int predicted = filter == 1 ? a : (filter == 2 ? b : (filter == 3 ? (a + b) / 2 : get_paeth(a, b, c)));
    row[i] = (unsigned char) (row[i] + predicted);
  }
  return true;
}

static unsigned get_sample(const unsigned char *row, size_t index, unsigned depth) {
  if (depth == 8) {
    return row[index];
  }
  if (depth == 16) {
    return ((row[2 * index] * 256u + row[2 * index + 1]) * 255u + 32767u) / 65535u;
  }
  size_t bit = index * depth;
  return (row[bit / 8] >> (8 - depth - bit % 8)) & ((1u << depth) - 1);
}

static bool get_png_pixel(const png_header *header, const unsigned char *row, size_t x, const unsigned char *palette,
                          size_t palette_length, pixel_color *result) {
  size_t index = x * header->channels;
  unsigned first = get_sample(row, index, header->depth);
  if (header->color_type == 3) {
    if (first >= palette_length) {
      return false;
    }
    *result = (pixel_color) {palette[3 * first], palette[3 * first + 1], palette[3 * first + 2]};
  } else if (header->channels < 3) {
    unsigned gray = header->depth < 8 ? first * 255 / ((1u << header->depth) - 1) : first;
    *result = (pixel_color) {(unsigned char) gray, (unsigned char) gray, (unsigned char) gray};
  } else {
    *result = (pixel_color) {(unsigned char) first, (unsigned char) get_sample(row, index + 1, header->depth),
                             (unsigned char) get_sample(row, index + 2, header->depth)};
  }
  return true;
}

static png_header read_header(char const *const name, const unsigned char *data, size_t length) {
  static const unsigned channels[7] = {1, 0, 3, 1, 2, 0, 4};
  if (length != 13) {
    fail(name, "invalid header");
  }
  png_header header = {
      .width = read_big_endian(data),
      .height = read_big_endian(data + 4),
      .depth = data[8],
      .color_type = data[9],
      .is_interlaced = data[12] == 1
  };
  if (header.width == 0 || header.height == 0 || header.width > MAX_SIDE || header.height > MAX_SIDE) {
    fail(name, "invalid size");
  }
  unsigned depth = header.depth;
  unsigned type = header.color_type;
  bool is_valid = type < 7 && channels[type] > 0 && data[10] == 0 && data[11] == 0 && data[12] < 2;
  bool is_small = depth == 1 || depth == 2 || depth == 4;
  is_valid = is_valid && (depth == 8 || (is_small && (type == 0 || type == 3)) || (depth == 16 && type != 3));
  if (!is_valid) {
    fail(name, "unsupported format");
  }
  header.channels = channels[type];
  return header;
}

static unsigned char *read_file(char const *const name, size_t *length) {
  FILE *file = fopen(name, "rb");
  if (file == NULL) {
    fail(name, "could not open it");
  }
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  unsigned char *data = size > 0 ? malloc((size_t) size) : NULL;
  if (data == NULL || fread(data, 1, (size_t) size, file) != (size_t) size) {
    fail(name, "could not load it");
  }
  fclose(file);
  *length = (size_t) size;
  return data;
}

bool is_png(char const *const name) {
  FILE *file = fopen(name, "rb");
  if (file == NULL) {
    return false;
  }
  unsigned char start[SIGNATURE_SIZE];
  bool result = fread(start, 1, SIGNATURE_SIZE, file) == SIGNATURE_SIZE &&
      memcmp(start, signature, SIGNATURE_SIZE) == 0;
  fclose(file);
  return result;
}

image read_png(char const *const name) {
  size_t length;
  unsigned char *data = read_file(name, &length);
  if (length < SIGNATURE_SIZE || memcmp(data, signature, SIGNATURE_SIZE) != 0) {
    fail(name, "it is not a PNG");
  }

  png_header header = {.width = 0};
  unsigned char palette[256 * 3] = {0};
  size_t palette_length = 0;
  unsigned char *compressed = malloc(length);
  if (compressed == NULL) {
    fail(name, "no memory");
  }
  size_t compressed_length = 0;
  size_t position = SIGNATURE_SIZE;
  bool is_finished = false;
  while (!is_finished) {
    if (length - position < 12) {
      fail(name, "truncated file");
    }
    size_t size = read_big_endian(data + position);
    const unsigned char *type = data + position + 4;
    const unsigned char *content = type + 4;
    if (size > length - position - 12) {
      fail(name, "truncated chunk");
    }
    if (get_crc(type, size + 4) != read_big_endian(content + size)) {
      fail(name, "corrupted chunk");
    }
    if (memcmp(type, "IHDR", 4) == 0) {
      header = read_header(name, content, size);
    } else if (header.width == 0) {
      fail(name, "missing header");
    } else if (memcmp(type, "PLTE", 4) == 0) {
      if (size > sizeof(palette) || size % 3 != 0) {
        fail(name, "invalid palette");
      }
      memcpy(palette, content, size);
      palette_length = size / 3;
    } else if (memcmp(type, "IDAT", 4) == 0) {
      memcpy(compressed + compressed_length, content, size);
      compressed_length += size;
    } else if (memcmp(type, "IEND", 4) == 0) {
      is_finished = true;
    } else if ((type[0] & 32) == 0) {
      fail(name, "unknown critical chunk");
    }
    position += size + 12;
  }
  free(data);

  const png_pass *passes = header.is_interlaced ? interlaced_passes : whole_pass;
  size_t number_of_passes = header.is_interlaced ? 7 : 1;
  size_t raw_length = 0;
  for (size_t i = 0; i < number_of_passes; i++) {
    size_t width = get_pass_side(header.width, passes[i].start_x, passes[i].step_x);
    size_t height = get_pass_side(header.height, passes[i].start_y, passes[i].step_y);
    raw_length += width > 0 ? height * (get_row_size(&header, width) + 1) : 0;
  }
  unsigned char *raw = malloc(raw_length);
  if (raw == NULL) {
    fail(name, "no memory");
  }
  if (!inflate_zlib(compressed, compressed_length, raw, raw_length)) {
    fail(name, "corrupted image data");
  }
  free(compressed);

  image result = new_image(header.width, header.height);
  if (result.data == NULL) {
    fail(name, "no memory");
  }
  size_t pixel_size = header.channels * header.depth < 8 ? 1 : header.channels * header.depth / 8;
  unsigned char *cursor = raw;
  for (size_t i = 0; i < number_of_passes; i++) {
    size_t width = get_pass_side(header.width, passes[i].start_x, passes[i].step_x);
    size_t height = width > 0 ? get_pass_side(header.height, passes[i].start_y, passes[i].step_y) : 0;
    size_t row_size = get_row_size(&header, width);
    unsigned char *previous = NULL;
    for (size_t y = 0; y < height; y++) {
      unsigned char *row = cursor + 1;
      if (!unfilter_row(row, previous, row_size, pixel_size, cursor[0])) {
        fail(name, "invalid filter");
      }
      for (size_t x = 0; x < width; x++) {
        pixel_color color;
        if (!get_png_pixel(&header, row, x, palette, palette_length, &color)) {
          fail(name, "invalid palette index");
        }
        put_pixel(result, passes[i].start_y + y * passes[i].step_y, passes[i].start_x + x * passes[i].step_x, color);
      }
      previous = row;
      cursor += row_size + 1;
    }
  }
  free(raw);
  return result;
}
