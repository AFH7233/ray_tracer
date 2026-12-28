#include "color.h"

color_RGB add_color(color_RGB a, color_RGB b) {
  color_RGB c = {
      .red = 0,
      .green = 0,
      .blue = 0
  };
  c.red = a.red + b.red;
  c.green = a.green + b.green;
  c.blue = a.blue + b.blue;
  return c;
}

color_RGB mix_color(color_RGB a, color_RGB b) {
  color_RGB c = {
      .red = 0,
      .green = 0,
      .blue = 0
  };
  c.red = a.red * b.red;
  c.red = isnan(c.red) ? COLOR_ERROR : c.red;
  c.green = a.green * b.green;
  c.green = isnan(c.green) ? COLOR_ERROR : c.green;
  c.blue = a.blue * b.blue;
  c.blue = isnan(c.blue) ? COLOR_ERROR : c.blue;
  return c;
}

color_RGB normalize_color(color_RGB a) {
  double norm = sqrt((a.red * a.red) + (a.blue * a.blue) + (a.green * a.green));
  color_RGB c = {
      .red = 0,
      .green = 0,
      .blue = 0
  };
  c.red = a.red / norm;
  c.green = a.green / norm;
  c.blue = a.blue / norm;
  return c;
}

color_RGB scale_color(color_RGB a, double k) {
  color_RGB c = {
      .red = 0,
      .green = 0,
      .blue = 0
  };
  c.red = a.red * k;
  c.red = isnan(c.red) ? COLOR_ERROR : c.red;
  c.green = a.green * k;
  c.green = isnan(c.green) ? COLOR_ERROR : c.green;
  c.blue = a.blue * k;
  c.blue = isnan(c.blue) ? COLOR_ERROR : c.blue;

  return c;
}

static double to_display(double value) {
  if (!(value > 0.0)) {
    return 0.0;
  }
  return value >= 1.0 ? 1.0 : pow(value, 1.0 / GAMMA);
}

pixel_color to_pixel_color(color_RGB normal) {
  pixel_color pixel = {
      .red = (unsigned char) (0.5 + to_display(normal.red) * 255.0),
      .green = (unsigned char) (0.5 + to_display(normal.green) * 255.0),
      .blue = (unsigned char) (0.5 + to_display(normal.blue) * 255.0)
  };
  return pixel;
}

double get_visible_error(double brightness, double deviation) {
  return 0.5 * (to_display(brightness + deviation) - to_display(brightness - deviation));
}
