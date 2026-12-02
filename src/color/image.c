#include "image.h"
#include <MagickWand/MagickWand.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PALETTE_SOURCE_DIMENSION 512

// Initialize MagickWand on first use.
void init_magickwand_once() {
  static int is_initialized = 0;
  if (!is_initialized) {
    MagickWandGenesis();
    is_initialized = 1;
  }
}

RawImage *image_load_from_file(const char *path) {
  init_magickwand_once();
  MagickWand *wand = NewMagickWand();
  if (!wand) {
    fprintf(stderr, "Failed to create MagickWand.\n");
    return NULL;
  }
  char actual_path[PATH_MAX];

  const char *ext = strrchr(path, '.');
  if (ext && (strcasecmp(ext, ".gif") == 0)) {
    // Append [0] to GIF files to only read the first frame
    snprintf(actual_path, sizeof(actual_path), "%s[0]", path);
  } else {
    // For all other formats, use path as-is
    snprintf(actual_path, sizeof(actual_path), "%s", path);
  }

  // Read the image
  if (MagickReadImage(wand, actual_path) == MagickFalse) {
    fprintf(stderr, "Failed to read image: %s\n", path);
    DestroyMagickWand(wand);
    return NULL;
  }

  // Downscale before exporting pixels. Palette extraction does not need the
  // full resolution image, and this avoids allocating tens of megabytes for
  // large wallpapers.
  size_t source_width = MagickGetImageWidth(wand);
  size_t source_height = MagickGetImageHeight(wand);
  if (source_width == 0 || source_height == 0) {
    DestroyMagickWand(wand);
    return NULL;
  }

  if (source_width > MAX_PALETTE_SOURCE_DIMENSION ||
      source_height > MAX_PALETTE_SOURCE_DIMENSION) {
    double scale = (double)MAX_PALETTE_SOURCE_DIMENSION /
                   (double)(source_width > source_height ? source_width
                                                         : source_height);
    size_t new_width = (size_t)(source_width * scale + 0.5);
    size_t new_height = (size_t)(source_height * scale + 0.5);
    if (new_width == 0)
      new_width = 1;
    if (new_height == 0)
      new_height = 1;

    if (MagickThumbnailImage(wand, new_width, new_height) == MagickFalse) {
      DestroyMagickWand(wand);
      return NULL;
    }
  }

  RawImage *raw_image = (RawImage *)malloc(sizeof(RawImage));
  if (!raw_image) {
    fprintf(stderr, "Failed to allocate memory for RawImage.\n");
    DestroyMagickWand(wand);
    return NULL;
  }

  raw_image->width = (int)MagickGetImageWidth(wand);
  raw_image->height = (int)MagickGetImageHeight(wand);
  raw_image->channels = 4;
  raw_image->pixels = NULL;

  if (raw_image->width <= 0 || raw_image->height <= 0) {
    free(raw_image);
    DestroyMagickWand(wand);
    return NULL;
  }

  size_t pixel_count = (size_t)raw_image->width * (size_t)raw_image->height;
  if (pixel_count > SIZE_MAX / (size_t)raw_image->channels) {
    fprintf(stderr, "Image is too large to process.\n");
    free(raw_image);
    DestroyMagickWand(wand);
    return NULL;
  }

  size_t buffer_size = pixel_count * (size_t)raw_image->channels;
  raw_image->pixels = (unsigned char *)malloc(buffer_size);
  if (!raw_image->pixels) {
    fprintf(stderr, "Failed to allocate memory for pixel buffer.\n");
    free(raw_image);
    DestroyMagickWand(wand);
    return NULL;
  }

  // Extract the pixels into our buffer in RGBA format
  if (MagickExportImagePixels(wand, 0, 0, raw_image->width, raw_image->height,
                              "RGBA", CharPixel,
                              raw_image->pixels) == MagickFalse) {
    fprintf(stderr, "Failed to export image pixels.\n");
    free(raw_image->pixels);
    free(raw_image);
    DestroyMagickWand(wand);
    return NULL;
  }

  DestroyMagickWand(wand);
  return raw_image;
}

void image_free(RawImage *img) {
  if (img) {
    if (img->pixels) {
      free(img->pixels);
    }
    free(img);
  }
}
