#include "utils.h"
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static bool quiet_mode = false;

float clamp_value(float amount) {
  if (amount < 0.0f)
    return 0.0f;
  if (amount > 1.0f)
    return 1.0f;
  return amount;
}

uint8_t clamp_byte(float value) {
  if (value < 0.0f)
    return 0;
  if (value > 255.0f)
    return 255;
  return (uint8_t)(value + 0.5f);
}

void preview_palette() {
  printf("\n");
  for (int i = 0; i < 16; i++) {
    printf("\033[48;5;%dm    \033[0m", i);
    if (i % 8 == 7)
      printf("\n");
  }
  printf("\n");
}

void set_quiet_mode(bool quiet) { quiet_mode = quiet; }

void logging(int log_level, const char *format, ...) {
  if (quiet_mode) {
    return;
  }

  static const char *color[] = {BLUE, YELLOW, RED};
  static const char type[] = {'I', 'W', 'E'};
  static const int max_level = sizeof(type) / sizeof(type[0]);

  if (log_level < 0 || log_level >= max_level)
    log_level = 0;

  va_list args;
  va_start(args, format);
  printf("[%s%c%s]: ", color[log_level], type[log_level], RESET);
  vprintf(format, args);
  printf("\n");
  va_end(args);
}
