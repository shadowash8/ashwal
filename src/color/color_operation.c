#include "color_operation.h"
#include "color_convertion.h"
#include "core.h"
#include "utils/utils.h"
#include <math.h>

Color darken_color(Color clr, float amount) {
  amount = clamp_value(amount);
  return (Color){
      .red = (uint8_t)(clr.red * (1.0f - amount)),
      .green = (uint8_t)(clr.green * (1.0f - amount)),
      .blue = (uint8_t)(clr.blue * (1.0f - amount)),
  };
}

Color lighten_color(Color clr, float amount) {
  amount = clamp_value(amount);
  return (Color){
      .red = (uint8_t)(clr.red + (255 - clr.red) * amount),
      .green = (uint8_t)(clr.green + (255 - clr.green) * amount),
      .blue = (uint8_t)(clr.blue + (255 - clr.blue) * amount),
  };
}

Color saturate_color(Color clr, float amount) {
  HSL hsl = rgb_to_hsl(clr);
  hsl.s = clamp_value(hsl.s + amount);
  Color result = hls_to_rgb(hsl);
  return result;
}

float w3_luminance(Color clr) {
  float channels[3] = {clr.red / 255.0f, clr.green / 255.0f, clr.blue / 255.0f};

  for (int i = 0; i < 3; ++i) {
    channels[i] = (channels[i] <= 0.04045f)
                      ? channels[i] / 12.92f
                      : powf((channels[i] + 0.055f) / 1.055f, 2.4f);
  }

  return 0.2126f * channels[0] + 0.7152f * channels[1] + 0.0722f * channels[2];
}

static Color blend_colors(Color from, Color to, float amount) {
  amount = clamp_value(amount);
  return (Color){
      .red = clamp_byte(from.red + (to.red - from.red) * amount),
      .green = clamp_byte(from.green + (to.green - from.green) * amount),
      .blue = clamp_byte(from.blue + (to.blue - from.blue) * amount),
  };
}

Color ensure_contrast_color(Color fg, Color bg, float ratio) {
  if (ratio <= 1.0f) {
    return fg;
  }

  // Blend towards white on dark backgrounds and towards black on light ones.
  // This preserves hue while lowering saturation as much as needed, which is
  // something a value-only binary search cannot do for saturated blues.
  bool dark_bg = w3_luminance(bg) < 0.5f;
  Color target = dark_bg ? (Color){255, 255, 255} : (Color){0, 0, 0};
  Color result = fg;

  for (int i = 0; i < 64; i++) {
    if (calculate_contrast_ratio(result, bg) >= ratio) {
      break;
    }
    result = blend_colors(result, target, 0.06f);
  }

  return result;
}

float calculate_contrast_ratio(Color color1, Color color2) {
  float lum1 = w3_luminance(color1);
  float lum2 = w3_luminance(color2);

  if (lum1 > lum2) {
    return (lum1 + 0.05f) / (lum2 + 0.05f);
  } else {
    return (lum2 + 0.05f) / (lum1 + 0.05f);
  }
}
