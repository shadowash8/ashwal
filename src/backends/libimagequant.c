#include "backend.h"
#include "core.h"

#include <libimagequant.h>

#define RESIZE_FACTOR 0.20f

int generate_palette_libimagequant(RawImage *image, Palette *palette) {
  if (!image || !palette || !image->pixels) {
    return -1;
  }

  liq_attr *attr = liq_attr_create();
  if (!attr) {
    return -1;
  }

  liq_set_max_colors(attr, 8); // Generate 8 colors
  liq_set_speed(attr, 6);      // Prefer speed; 8 colors is a small palette
  liq_set_quality(attr, 0, 100);

  liq_image *liq_img = liq_image_create_rgba(attr, image->pixels, image->width,
                                             image->height, 0);
  if (!liq_img) {
    liq_attr_destroy(attr);
    return -1;
  }

  liq_result *res;
  if (liq_image_quantize(liq_img, attr, &res) != LIQ_OK) {
    liq_image_destroy(liq_img);
    liq_attr_destroy(attr);
    return -1;
  }

  const liq_palette *liq_pal = liq_get_palette(res);

  if (!liq_pal || liq_pal->count == 0) {
    liq_result_destroy(res);
    liq_image_destroy(liq_img);
    liq_attr_destroy(attr);
    return -1;
  }

  // Fill the first 8 palette slots. Some images (for example near-grayscale
  // ones) produce fewer than 8 colors; repeat the last valid entry instead of
  // leaving black slots behind.
  for (int i = 0; i < 8; ++i) {
    size_t source = (size_t)i < liq_pal->count ? (size_t)i
                                               : liq_pal->count - 1;
    palette->colors[i].red = liq_pal->entries[source].r;
    palette->colors[i].green = liq_pal->entries[source].g;
    palette->colors[i].blue = liq_pal->entries[source].b;
  }

  liq_result_destroy(res);
  liq_image_destroy(liq_img);
  liq_attr_destroy(attr);

  return 0;
}

ImageBackend libimagequant = {.name = "libimagequant",
                              .init_backend = NULL,
                              .terminate_backend = NULL,
                              .generate_palette =
                                  generate_palette_libimagequant};
