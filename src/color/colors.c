#include "colors.h"
#include "color_convertion.h"
#include "color_operation.h"
#include <math.h>

#define TARGET_DARK_BG_LUMINANCE 0.006f
#define TARGET_LIGHT_BG_LUMINANCE 0.85f
#define MIN_VALUE 0.25f
#define MIN_SATURATION 0.20f
#define MIN_CONTRAST_RATIO_LIGHT 4.5f
#define MIN_CONTRAST_RATIO_DARK 4.5f
#define FOREGROUND_CONTRAST_RATIO 7.0f
#define VALUE_BOOST 0.3f
#define SATURATION_BOOST 0.4f
#define MAX_FOREGROUND_SATURATION 0.12f

// Pre-processes the palette to boost colors from dark images
static void boost_dark_colors(Palette *palette) {
  // Iterate through the 6 primary accent colors
  for (int i = 1; i < 7; i++) {
    HSV hsv = rgb_to_hsv(palette->colors[i]);

    bool needs_boost = false;

    // If the color is too dark, boost its value (brightness)
    if (hsv.v < MIN_VALUE) {
      hsv.v += VALUE_BOOST * (1.0f - hsv.v);
      needs_boost = true;
    }

    // If the color is too desaturated (grayish), boost its saturation. Do not
    // do this for pure grays: their hue is undefined and boosting would turn
    // them into arbitrary red/tinted colors.
    if (hsv.s > 0.01f && hsv.s < MIN_SATURATION) {
      hsv.s += SATURATION_BOOST * (1.0f - hsv.s);
      needs_boost = true;
    }

    // If changes were made, convert back to RGB and update the palette
    if (needs_boost) {
      palette->colors[i] = hsv_to_rgb(hsv);
    }
  }
}

static void saturate_all_colors(Palette *palette, float amount) {
  if (amount != 0.0f) {
    for (int i = 0; i < PALETTE_MAX_SIZE; i++) {
      if (i != 7 && i != 15) {
        palette->colors[i] = saturate_color(palette->colors[i], amount);
      }
    }
  }
}

static Color darken_to_luminance(Color color, float target) {
  if (w3_luminance(color) <= target) {
    return color;
  }

  float low = 0.0f;
  float high = 1.0f;
  for (int i = 0; i < 16; i++) {
    float amount = (low + high) / 2.0f;
    if (w3_luminance(darken_color(color, amount)) > target) {
      low = amount;
    } else {
      high = amount;
    }
  }
  return darken_color(color, high);
}

static Color lighten_to_luminance(Color color, float target) {
  if (w3_luminance(color) >= target) {
    return color;
  }

  float low = 0.0f;
  float high = 1.0f;
  for (int i = 0; i < 16; i++) {
    float amount = (low + high) / 2.0f;
    if (w3_luminance(lighten_color(color, amount)) < target) {
      low = amount;
    } else {
      high = amount;
    }
  }
  return lighten_color(color, high);
}

static void ensure_contrast(Palette *palette, float contrast, bool light,
                            Color background_color) {
  // A value of 0 disables the pass entirely. Any other value is treated as a
  // request for at least the WCAG minimum for the current mode.
  if (contrast <= 0.0f) {
    return;
  }

  float minimum_ratio =
      light ? MIN_CONTRAST_RATIO_LIGHT : MIN_CONTRAST_RATIO_DARK;
  float ratio = fmaxf(contrast, minimum_ratio);

  // Contrast is enforced for every foreground and accent color. The primary
  // foreground (color15) gets a stricter target because it is used for text.
  for (int i = 1; i < PALETTE_MAX_SIZE; i++) {
    float target_ratio =
        i == 15 ? fmaxf(ratio, FOREGROUND_CONTRAST_RATIO) : ratio;
    palette->colors[i] = ensure_contrast_color(
        palette->colors[i], background_color, target_ratio);
  }
}

static void generate_16_colors(Palette *palette) {
  if (palette->mode == LIGHT) {
    palette->colors[7] = darken_color(palette->colors[0], 0.60);
    palette->colors[8] = darken_color(palette->colors[0], 0.30);
  } else {
    palette->colors[7] = lighten_color(palette->colors[0], 0.60);
    palette->colors[7] = saturate_color(palette->colors[7], 0.05);
    palette->colors[8] = lighten_color(palette->colors[0], 0.40);
    palette->colors[8] = saturate_color(palette->colors[8], 0.10);
  }

  // Derive the foreground from the dominant accent hue. Keep it nearly
  // neutral, then let ensure_contrast() guarantee readability. A neutral
  // near-white/near-black is still used as the fallback if the accent hue is
  // unavailable.
  HSV fg = rgb_to_hsv(palette->colors[6]);
  fg.s = fminf(fg.s, MAX_FOREGROUND_SATURATION);
  fg.v = palette->mode == LIGHT ? 0.12f : 0.88f;
  palette->colors[15] = hsv_to_rgb(fg);

  // Generate bright accent colors (9-14) from base accent colors (1-6)
  if (palette->mode == DARK) {
    for (int i = 1; i < 7; i++) {
      palette->colors[i + 8] = lighten_color(palette->colors[i], 0.25);
      palette->colors[i + 8] = saturate_color(palette->colors[i + 8], 0.30);
    }
  } else {
    if (palette->cols16_mode == LIGHTEN) {
      for (int i = 1; i < 7; i++) {
        palette->colors[i + 8] = lighten_color(palette->colors[i], 0.15);
      }
    } else {
      for (int i = 1; i < 7; i++) {
        palette->colors[i + 8] = darken_color(palette->colors[i], 0.15);
      }
    }
  }
}

void process_colors(Palette *palette, float saturation_amount,
                    float contrast_ratio) {
  // First, check if we are in dark mode and boost colors if they are too
  // dark/desaturated
  if (palette->mode == DARK) {
    boost_dark_colors(palette);
  }

  // Make sure the background really is dark or light enough for the chosen
  // mode. This is based on perceived luminance instead of individual channel
  // thresholds so saturated colors (pure blue, green, cyan, ...) work too.
  if (palette->mode == LIGHT) {
    palette->colors[0] = lighten_to_luminance(
        palette->colors[0], TARGET_LIGHT_BG_LUMINANCE);
  } else {
    palette->colors[0] = darken_to_luminance(
        palette->colors[0], TARGET_DARK_BG_LUMINANCE);
  }

  // Generate the 16 colors
  generate_16_colors(palette);

  // Apply overall saturation and contrast adjustments
  saturate_all_colors(palette, saturation_amount);
  ensure_contrast(palette, contrast_ratio, palette->mode == LIGHT,
                  palette->colors[0]);
}
