#include "image.h"
#include "png_reader.h"

#define MAX_BMP_SIDE 32768

static uint32_t getInt(const unsigned char *data, size_t index) {
  return ((uint32_t)data[index + 3] << 24) | ((uint32_t)data[index + 2] << 16) |
         ((uint32_t)data[index + 1] << 8) | (uint32_t)data[index];
}

/*
 * Writes a very simple bmp file
 */
bool write_bmp(char const *const name, image image) {
  size_t width = image.width;
  size_t height = image.height;
  unsigned char *screen = image.data;
  size_t padding = width % 4;
  size_t dataSize = height * (width * 3 + padding);
  unsigned char *data = calloc(dataSize, sizeof(char));
  for (size_t i = 0; i < width; i++) {
    for (size_t j = 0; j < height; j++) {
      for (size_t k = 0; k < 3; k++) {
        data[getDataIndex(i, j, k, width, height, padding)] =
            screen[getImageIndex(i, j, k, width, height)];
      }
    }
  }

  size_t offset = 54;
  size_t fileSize = dataSize + offset; // using default header size
  FILE *file = fopen(name, "wb+");
  if (file == NULL) {
    fprintf(stderr, "Could not write file %s\n", name);
    free(data);
    return false;
  }
  unsigned char *header = calloc(14, sizeof(unsigned char));
  header[0] = 'B';
  header[1] = 'M';
  int2byte(header, 2, fileSize);
  int2byte(header, 10, offset);

  unsigned char *headerInfo = calloc(40, sizeof(unsigned char));

  int2byte(headerInfo, 0, 40);
  int2byte(headerInfo, 4, width);
  int2byte(headerInfo, 8, height);
  short2byte(headerInfo, 12, 1);
  short2byte(headerInfo, 14, 24);
  int2byte(headerInfo, 16, 0);
  int2byte(headerInfo, 20, dataSize);
  int2byte(headerInfo, 24, 0);
  int2byte(headerInfo, 28, 0);
  int2byte(headerInfo, 32, 0);
  int2byte(headerInfo, 36, 0);

  fwrite(header, sizeof(unsigned char), 14, file);
  fflush(file);
  fwrite(headerInfo, sizeof(unsigned char), 40, file);
  fflush(file);
  fwrite(data, sizeof(unsigned char), dataSize, file);

  fflush(file);
  fclose(file);
  free(data);
  free(header);
  free(headerInfo);
  return true;
}

image new_image(size_t width, size_t height) {
  unsigned char *data = calloc(width * height * 3, sizeof(unsigned char));
  image screen = {width, height, data};
  return screen;
}

void free_image(image screen) { free(screen.data); }

void put_pixel(image image, size_t y, size_t x, pixel_color color) {
  image.data[getImageIndex(x, y, 0, image.width, image.height)] = color.red;
  image.data[getImageIndex(x, y, 1, image.width, image.height)] = color.green;
  image.data[getImageIndex(x, y, 2, image.width, image.height)] = color.blue;
}

pixel_color get_pixel(image image, size_t y, size_t x) {
  pixel_color pixel = {
      .red = image.data[getImageIndex(x, y, 0, image.width, image.height)],
      .green = image.data[getImageIndex(x, y, 1, image.width, image.height)],
      .blue = image.data[getImageIndex(x, y, 2, image.width, image.height)]};
  return pixel;
}

image read_bmp(char const *const name) {
  FILE *file = fopen(name, "rb");
  if (!file) {
    fprintf(stderr, "Could not open file %s\n", name);
    exit(EXIT_FAILURE);
  }

  unsigned char header[54];
  if (fread(header, sizeof(unsigned char), 54, file) != 54) {
    fprintf(stderr, "Invalid BMP file %s\n", name);
    fclose(file);
    exit(EXIT_FAILURE);
  }

  if (header[0] != 'B' || header[1] != 'M') {
    fprintf(stderr, "Not a BMP file %s\n", name);
    fclose(file);
    exit(EXIT_FAILURE);
  }

  size_t dataPos = getInt(header, 10);
  int32_t signedWidth = (int32_t)getInt(header, 18);
  int32_t signedHeight = (int32_t)getInt(header, 22);
  unsigned short bpp = buildShort(header, 28);
  uint32_t compression = getInt(header, 30);
  bool isTopDown = signedHeight < 0;
  size_t width = (size_t)signedWidth;
  size_t height = (size_t)(isTopDown ? -(int64_t)signedHeight : signedHeight);

  if (dataPos == 0)
    dataPos = 54;

  if (signedWidth <= 0 || height == 0 || signedWidth > MAX_BMP_SIDE ||
      height > MAX_BMP_SIDE) {
    fprintf(stderr, "Invalid size in BMP file %s\n", name);
    fclose(file);
    exit(EXIT_FAILURE);
  }

  if (bpp != 24 || compression != 0) {
    fprintf(stderr, "Only uncompressed 24-bit BMP supported. File: %s BPP: %d\n",
            name, bpp);
    fclose(file);
    exit(EXIT_FAILURE);
  }

  // Calculate stride (row size including padding)
  size_t stride = (width * 3 + 3) & ~(size_t)3;
  size_t bufferSize = stride * height;

  unsigned char *buffer = calloc(bufferSize, sizeof(unsigned char));
  if (buffer == NULL || fseek(file, dataPos, SEEK_SET) != 0 ||
      fread(buffer, sizeof(unsigned char), bufferSize, file) != bufferSize) {
    fprintf(stderr, "Truncated BMP file %s\n", name);
    fclose(file);
    exit(EXIT_FAILURE);
  }
  fclose(file);

  image img = new_image(width, height);
  size_t padding = stride - (width * 3);

  unsigned char *cursor = buffer;
  for (size_t y = 0; y < height; y++) {
    for (size_t x = 0; x < width; x++) {
      unsigned char b = *cursor++;
      unsigned char g = *cursor++;
      unsigned char r = *cursor++;

      pixel_color p = {.red = r, .green = g, .blue = b};
      put_pixel(img, isTopDown ? y : height - 1 - y, x, p);
    }
    cursor += padding;
  }

  free(buffer);
  return img;
}

image read_image(char const *const name) {
  return is_png(name) ? read_png(name) : read_bmp(name);
}
