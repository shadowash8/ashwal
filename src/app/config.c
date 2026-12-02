#include "config.h"
#include "utils/path.h"
#include "utils/utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void parse_config_value(Config *config, const char *key,
                               const char *value) {
  if (strcmp(key, "out_dir") == 0) {
    if (strlen(value) > 0) {
      char *expanded = expand_home(value);
      if (!expanded) {
        logging(ERROR, "Failed to allocate out_dir");
        return;
      }
      free(config->out_dir);
      config->out_dir = expanded;
    }
  } else if (strcmp(key, "current_wallpaper") == 0) {
    char *expanded = expand_home(value);
    if (!expanded) {
      logging(ERROR, "Failed to allocate current_wallpaper");
      return;
    }
    free(config->current_wallpaper);
    config->current_wallpaper = expanded;
  } else if (strcmp(key, "backend") == 0) {
    char *copy = strdup(value);
    if (!copy) {
      logging(ERROR, "Failed to allocate backend");
      return;
    }
    free(config->backend);
    config->backend = copy;
  } else if (strcmp(key, "alpha") == 0) {
    if (strlen(value) > 0) {
      config->alpha = strtof(value, NULL);
      if (config->alpha < 0.0f)
        config->alpha = 0.0f;
      if (config->alpha > 1.0f)
        config->alpha = 1.0f;
    }
  } else if (strcmp(key, "saturation") == 0) {
    if (strlen(value) > 0) {
      config->saturation = strtof(value, NULL);
    }
  } else if (strcmp(key, "contrast") == 0) {
    if (strlen(value) > 0) {
      config->contrast = strtof(value, NULL);
    }
  } else if (strcmp(key, "mode") == 0) {
    if (strcmp(value, "dark") == 0) {
      config->mode = DARK;
    } else if (strcmp(value, "light") == 0) {
      config->mode = LIGHT;
    } else if (strlen(value) > 0) {
      logging(WARN, "Invalid mode value in config: %s. Using default.", value);
    }
  } else if (strcmp(key, "cols16_mode") == 0) {
    if (strcmp(value, "darken") == 0) {
      config->cols16_mode = DARKEN;
    } else if (strcmp(value, "lighten") == 0) {
      config->cols16_mode = LIGHTEN;
    } else if (strcmp(value, "none") == 0) {
      config->cols16_mode = NONE;
    } else if (strlen(value) > 0) {
      logging(WARN, "Invalid cols16_mode value in config: %s. Using default.",
              value);
    }
  }
}

static void create_config_subdirectories(const char *config_dir_path) {
  char *templates_dir = build_path(config_dir_path, "templates");
  if (templates_dir) {
    if (validate_or_create_dir(templates_dir) != 0) {
      logging(ERROR, "Failed to create templates directory: %s", templates_dir);
    }
    free(templates_dir);
  }

  char *themes_dir = build_path(config_dir_path, "themes");
  if (themes_dir) {
    if (validate_or_create_dir(themes_dir) != 0) {
      logging(ERROR, "Failed to create themes directory: %s", themes_dir);
    }

    char *dark_themes_dir = build_path(themes_dir, "dark");
    if (dark_themes_dir) {
      if (validate_or_create_dir(dark_themes_dir) != 0) {
        logging(ERROR, "Failed to create dark themes directory: %s",
                dark_themes_dir);
      }
      free(dark_themes_dir);
    }

    char *light_themes_dir = build_path(themes_dir, "light");
    if (light_themes_dir) {
      if (validate_or_create_dir(light_themes_dir) != 0) {
        logging(ERROR, "Failed to create light themes directory: %s",
                light_themes_dir);
      }
      free(light_themes_dir);
    }
    free(themes_dir);
  }

  char *backends_dir = build_path(config_dir_path, "backends");
  if (backends_dir) {
    if (validate_or_create_dir(backends_dir) != 0) {
      logging(ERROR, "Failed to create backends directory: %s", backends_dir);
    }
    free(backends_dir);
  }
}

Config *load_config(void) {
  Config *config = calloc(1, sizeof(Config));
  if (!config) {
    perror("Failed to allocate config");
    return NULL;
  }

  // Set default values (these can be overridden by CLI arguments)
  config->out_dir = expand_home("~/.cache/ashwal/"); // Default out_dir
  config->current_wallpaper = NULL; // Loaded from config, overridden by CLI
  config->backend = NULL;           // Loaded from config, overridden by CLI
  config->mode = DARK;              // Default mode
  config->cols16_mode = DARKEN;     // Default 16-color generation mode
  config->saturation = 0.0f;        // Default saturation
  config->contrast = 1.0f;          // Enforce the minimum contrast ratio
  config->alpha = 1.0;              // Default alpha

  char *expanded_path = expand_home(CONFIG_PATH);
  FILE *file = fopen(expanded_path, "r");
  if (!file) {
    logging(WARN, "Config file not found, using default values.");
    free(expanded_path);
    return config;
  }

  char line[MAX_LINE_LENGTH];

  while (fgets(line, sizeof(line), file)) {
    char *trimmed_line = line;
    while (*trimmed_line == ' ' || *trimmed_line == '\t')
      trimmed_line++;
    size_t len = strlen(trimmed_line);
    while (len > 0 &&
           (trimmed_line[len - 1] == '\n' || trimmed_line[len - 1] == '\r' ||
            trimmed_line[len - 1] == ' ' || trimmed_line[len - 1] == '\t')) {
      trimmed_line[--len] = '\0';
    }

    if (len == 0 || trimmed_line[0] == '#' || trimmed_line[0] == ';' ||
        (trimmed_line[0] == '[' && trimmed_line[len - 1] == ']')) {
      continue;
    }

    char *equals = strchr(trimmed_line, '=');
    if (!equals) {
      continue;
    }

    *equals = '\0';
    char *key = trimmed_line;
    char *value = equals + 1;
    while (*key == ' ' || *key == '\t')
      key++;
    len = strlen(key);
    while (len > 0 && (key[len - 1] == ' ' || key[len - 1] == '\t'))
      key[--len] = '\0';
    while (*value == ' ' || *value == '\t')
      value++;

    parse_config_value(config, key, value);
  }

  fclose(file);
  free(expanded_path);
  return config;
}

void save_config(const Config *config) {
  char *expanded_path = expand_home(CONFIG_PATH);
  char *config_dir_path = expand_home(CONFIG_DIR);
  if (validate_or_create_dir(config_dir_path) != 0) {
    logging(ERROR, "Failed to create config directory: %s", config_dir_path);
    free(config_dir_path);
    free(expanded_path);
    return;
  }
  create_config_subdirectories(config_dir_path);
  free(config_dir_path);

  FILE *file = fopen(expanded_path, "w");
  if (!file) {
    logging(ERROR, "Failed to open config file for writing: %s", expanded_path);
    free(expanded_path);
    return;
  }

  fprintf(file, "[general]\n");
  fprintf(file, "out_dir = %s\n", config->out_dir ? config->out_dir : "");
  fprintf(file, "current_wallpaper = %s\n",
          config->current_wallpaper ? config->current_wallpaper : "");
  fprintf(file, "backend = %s\n", config->backend ? config->backend : "ashwal");
  fprintf(file, "\n[theme]\n");
  fprintf(file, "alpha = %.2f\n", config->alpha);
  fprintf(file, "saturation = %.2f\n", config->saturation);
  fprintf(file, "contrast = %.2f\n", config->contrast);
  fprintf(file, "mode = %s\n", config->mode == DARK ? "dark" : "light");
  fprintf(file, "cols16_mode = %s\n",
          config->cols16_mode == DARKEN
              ? "darken"
              : (config->cols16_mode == LIGHTEN ? "lighten" : "none"));

  fclose(file);
  free(expanded_path);
  logging(INFO, "Config saved to %s", CONFIG_PATH);
}

void free_config(Config *config) {
  if (config) {
    free(config->out_dir);
    free(config->current_wallpaper);
    free(config->backend);
    free(config);
  }
}
