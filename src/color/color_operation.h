#pragma once

#include "core.h"

Color darken_color(Color clr, float amount);
Color lighten_color(Color clr, float amount);
Color saturate_color(Color clr, float amount);
float w3_luminance(Color clr);
Color ensure_contrast_color(Color fg, Color bg, float ratio);
float calculate_contrast_ratio(Color color1, Color color2);
