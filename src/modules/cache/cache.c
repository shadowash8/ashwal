#include "cache.h"
#include "utils/path.h"
#include "utils/utils.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CACHE_SCHEMA_VERSION 3

static uint64_t hash_string(const char *str) {
  // FNV-1a. Used to keep caches for different wallpapers with the same
  // basename from overwriting each other.
  uint64_t hash = 1469598103934665603ULL;
  for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
    hash ^= *p;
    hash *= 1099511628211ULL;
  }
  return hash;
}

static void generate_cache_filename(char *buffer, size_t buffer_size,
                                    const Palette *palette,
                                    const char *cache_dir,
                                    const char *backend_name) {
  char *expanded_cache_dir = expand_home(cache_dir);
  if (!expanded_cache_dir) {
    buffer[0] = '\0';
    return;
  }

  const char *wallpaper = palette->wallpaper ? palette->wallpaper : "";
  const char *filename = strrchr(wallpaper, '/');
  filename = filename ? filename + 1 : wallpaper;

  const char *mode_str = (palette->mode == DARK) ? "dark" : "light";
  const char *cols16_mode_str = palette->cols16_mode == DARKEN
                                    ? "darken"
                                    : (palette->cols16_mode == LIGHTEN ? "lighten"
                                                                       : "none");
  uint64_t path_hash = hash_string(wallpaper);

  snprintf(buffer, buffer_size,
           "%s/schemes/v%d_%016llx_%s_%s_%s_s%.2f_c%.2f_a%.2f_%s.ashwal",
           expanded_cache_dir, CACHE_SCHEMA_VERSION,
           (unsigned long long)path_hash, filename, mode_str,
           cols16_mode_str, palette->saturation, palette->contrast,
           palette->alpha, backend_name);
  free(expanded_cache_dir);
}

void save_palette_to_cache(const Palette *palette, const char *cache_dir,
                           const char *backend_name) {
  char cache_filepath[PATH_MAX];
  generate_cache_filename(cache_filepath, sizeof(cache_filepath), palette,
                          cache_dir, backend_name);
  if (cache_filepath[0] == '\0') {
    logging(ERROR, "Failed to build cache file path.");
    return;
  }

  char *expanded_cache_dir = expand_home(cache_dir);
  if (!expanded_cache_dir) {
    logging(ERROR, "Failed to expand cache directory: %s", cache_dir);
    return;
  }
  char *cache_dir_path = build_path(expanded_cache_dir, "schemes");
  free(expanded_cache_dir);
  if (!cache_dir_path) {
    return;
  }

  if (validate_or_create_dir(cache_dir_path) != 0) {
    logging(ERROR, "Failed to create cache directory: %s", cache_dir_path);
    free(cache_dir_path);
    return;
  }

  FILE *file = fopen(cache_filepath, "w");
  if (!file) {
    logging(ERROR, "Failed to open cache file for writing: %s", cache_filepath);
    free(cache_dir_path);
    return;
  }
  free(cache_dir_path);

  fprintf(file, "schema=%d\n", CACHE_SCHEMA_VERSION);
  fprintf(file, "wallpaper=%s\n", palette->wallpaper ? palette->wallpaper : "");
  fprintf(file, "alpha=%.2f\n", palette->alpha);

  for (int i = 0; i < PALETTE_MAX_SIZE; i++) {
    fprintf(file, "color%d=%d,%d,%d\n", i, palette->colors[i].red,
            palette->colors[i].green, palette->colors[i].blue);
  }

  fclose(file);
  logging(INFO, "Palette saved to cache: %s", cache_filepath);
}

int load_palette_from_cache(Palette *palette, const char *cache_dir,
                            const char *backend_name) {
  char cache_filepath[PATH_MAX];
  generate_cache_filename(cache_filepath, sizeof(cache_filepath), palette,
                          cache_dir, backend_name);
  if (cache_filepath[0] == '\0') {
    return -1;
  }

  FILE *file = fopen(cache_filepath, "r");
  if (!file) {
    return -1;
  }

  char line[PATH_MAX + 64];
  int schema = 0;
  int colors_loaded = 0;
  bool seen_colors[PALETTE_MAX_SIZE] = {false};
  bool wallpaper_matches = false;

  while (fgets(line, sizeof(line), file)) {
    char *newline = strchr(line, '\n');
    if (newline)
      *newline = '\0';
    char *carriage = strchr(line, '\r');
    if (carriage)
      *carriage = '\0';

    char *equals = strchr(line, '=');
    if (!equals)
      continue;

    *equals = '\0';
    const char *key = line;
    const char *value = equals + 1;

    if (strcmp(key, "schema") == 0) {
      schema = atoi(value);
    } else if (strcmp(key, "wallpaper") == 0) {
      wallpaper_matches =
          palette->wallpaper && strcmp(value, palette->wallpaper) == 0;
    } else if (strcmp(key, "alpha") == 0) {
      palette->alpha = strtof(value, NULL);
    } else if (strncmp(key, "color", 5) == 0) {
      int index = atoi(key + 5);
      if (index >= 0 && index < PALETTE_MAX_SIZE) {
        int r, g, b;
        if (sscanf(value, "%d,%d,%d", &r, &g, &b) == 3) {
          palette->colors[index] = (Color){(uint8_t)r, (uint8_t)g, (uint8_t)b};
          if (!seen_colors[index]) {
            seen_colors[index] = true;
            colors_loaded++;
          }
        } else {
          logging(WARN, "Failed to parse color from cache file for index %d.",
                  index);
        }
      }
    }
  }

  fclose(file);

  if (schema != CACHE_SCHEMA_VERSION || !wallpaper_matches ||
      colors_loaded != PALETTE_MAX_SIZE) {
    logging(WARN, "Ignoring incomplete or outdated cache: %s", cache_filepath);
    return -1;
  }

  logging(INFO, "Found cache: %s", cache_filepath);
  return 0;
}
