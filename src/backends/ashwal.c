#include "backend.h"
#include "core.h"
#include <MagickWand/MagickWand.h>
#include <stdbool.h>
#include <stdio.h>

void init_magickwand() {
  if (!IsMagickWandInstantiated()) {
    MagickWandGenesis();
  }
}

void terminate_magickwand() {
  if (IsMagickWandInstantiated()) {
    MagickWandTerminus();
  }
}

int generate_palette_ashwal(RawImage *image, Palette *palette) {
  if (!image || !palette || !image->pixels) {
    return -1;
  }

  MagickWand *wand = NewMagickWand();
  if (!wand) {
    return -1;
  }

  // Create a new MagickWand from the raw pixel data
  if (MagickConstituteImage(wand, image->width, image->height, "RGBA",
                            CharPixel, image->pixels) == MagickFalse) {
    DestroyMagickWand(wand);
    return -1;
  }

  if (MagickSetImageColorspace(wand, LabColorspace) == MagickFalse) {
    DestroyMagickWand(wand);
    return -1;
  }

  const size_t colors = 8;

  if (MagickQuantizeImage(wand, colors, LabColorspace, 0,
                          FloydSteinbergDitherMethod,
                          MagickFalse) == MagickFalse) {
    DestroyMagickWand(wand);
    return -1;
  }

  PixelWand *pixel = NewPixelWand();
  if (!pixel) {
    DestroyMagickWand(wand);
    return -1;
  }

  int status = 0;

  for (size_t i = 0; i < colors; i++) {
    if (MagickGetImageColormapColor(wand, i, pixel) == MagickFalse) {
      status = -1;
      break;
    }

    palette->colors[i] = (Color){
        .red = (uint8_t)(PixelGetRed(pixel) * 255),
        .green = (uint8_t)(PixelGetGreen(pixel) * 255),
        .blue = (uint8_t)(PixelGetBlue(pixel) * 255),
    };
  }

  DestroyPixelWand(pixel);
  DestroyMagickWand(wand);
  return status;
}

ImageBackend ashwal = {.name = "ashwal",
                     .init_backend = init_magickwand,
                     .terminate_backend = terminate_magickwand,
                     .generate_palette = generate_palette_ashwal};
