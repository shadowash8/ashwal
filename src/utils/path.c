#include "path.h"
#include "utils.h"
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <strings.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static bool has_supported_image_extension(const char *filename) {
  const char *extension = strrchr(filename, '.');
  if (!extension) {
    return false;
  }

  return strcasecmp(extension, ".jpg") == 0 ||
         strcasecmp(extension, ".jpeg") == 0 ||
         strcasecmp(extension, ".png") == 0 ||
         strcasecmp(extension, ".gif") == 0;
}

char *expand_home(const char *path) {
  if (!path)
    return NULL;

  if (path[0] == '~') {
    const char *home = getenv("HOME");
    if (!home)
      home = "/tmp";

    size_t len = strlen(home) + strlen(path + 1) + 1;
    char *out = malloc(len);
    if (!out)
      return NULL;
    snprintf(out, len, "%s%s", home, path + 1);
    return out;
  }

  return strdup(path);
}

static int mkdir_p(const char *path, mode_t mode) {
  char tmp[PATH_MAX];
  char *p = NULL;
  size_t len;

  if (!path || path[0] == '\0') {
    errno = EINVAL;
    return -1;
  }

  if (snprintf(tmp, sizeof(tmp), "%s", path) >= (int)sizeof(tmp)) {
    errno = ENAMETOOLONG;
    return -1;
  }
  len = strlen(tmp);

  while (len > 1 && tmp[len - 1] == '/') {
    tmp[--len] = '\0';
  }

  for (p = tmp + 1; *p; p++) {
    if (*p == '/') {
      *p = 0;
      if (mkdir(tmp, mode) != 0 && errno != EEXIST) {
        return -1;
      }
      *p = '/';
    }
  }

  return mkdir(tmp, mode);
}

int validate_or_create_dir(const char *dir_in) {
  if (!dir_in) {
    errno = EINVAL;
    logging(ERROR, "validate_or_create_dir: NULL input\n");
    return -1;
  }

  char *dir = expand_home(dir_in);
  if (!dir) {
    errno = ENAMETOOLONG;
    return -1;
  }

  int result = 0;
  if (mkdir_p(dir, 0700) != 0 && errno != EEXIST) {
    perror("Failed to create directory");
    result = -1;
  }

  free(dir);
  return result;
}

char *get_random_image_path(const char *directory_in) {
  char *directory = expand_home(directory_in);
  if (!directory) {
    logging(ERROR, "Failed to expand home directory for: %s", directory_in);
    return NULL;
  }

  DIR *d;
  struct dirent *dir;
  char **image_files = NULL;
  int count = 0;
  int capacity = 0;
  char *random_image_path = NULL;

  d = opendir(directory);
  if (!d) {
    logging(ERROR, "Could not open directory: %s\n", directory);
    free(directory);
    return NULL;
  }

  while ((dir = readdir(d)) != NULL) {
    if (!has_supported_image_extension(dir->d_name)) {
      continue;
    }

    char *name = strdup(dir->d_name);
    if (!name) {
      logging(ERROR, "Memory allocation failed for file name.\n");
      closedir(d);
      free(directory);
      for (int i = 0; i < count; i++) {
        free(image_files[i]);
      }
      free(image_files);
      return NULL;
    }

    if (count == capacity) {
      int new_capacity = capacity ? capacity * 2 : 32;
      char **resized =
          realloc(image_files, sizeof(char *) * (size_t)new_capacity);
      if (!resized) {
        logging(ERROR, "Memory allocation failed for image files.\n");
        free(name);
        closedir(d);
        free(directory);
        for (int i = 0; i < count; i++) {
          free(image_files[i]);
        }
        free(image_files);
        return NULL;
      }
      image_files = resized;
      capacity = new_capacity;
    }

    image_files[count] = name;
    count++;
  }
  closedir(d);

  if (count == 0) {
    logging(ERROR, "No image files found in directory: %s\n", directory);
    free(directory);
    return NULL;
  }

  unsigned int seed =
      (unsigned int)time(NULL) ^ (unsigned int)getpid();
  int random_index = rand_r(&seed) % count;
  char *selected_file = image_files[random_index];

  random_image_path = build_path(directory, selected_file);
  if (!random_image_path) {
    logging(ERROR, "Memory allocation failed for random image path.");
  }

  for (int i = 0; i < count; i++) {
    free(image_files[i]);
  }
  free(image_files);
  free(directory);

  return random_image_path;
}

char *normalize_cli_path(const char *path) {
  char *expanded_path = expand_home(path);
  if (!expanded_path)
    return NULL;

  char *resolved_path = realpath(expanded_path, NULL);
  if (resolved_path) {
    free(expanded_path);
    return resolved_path;
  }

  return expanded_path;
}

char *build_path(const char *path1, const char *path2) {
  if (!path1)
    path1 = "";
  if (!path2)
    path2 = "";

  size_t len1 = strlen(path1);
  size_t len2 = strlen(path2);
  bool needs_separator =
      len1 > 0 && len2 > 0 && path1[len1 - 1] != '/' && path2[0] != '/';

  size_t buffer_size = len1 + len2 + (needs_separator ? 1 : 0) + 1;
  char *new_path = malloc(buffer_size);
  if (!new_path) {
    logging(ERROR, "Memory allocation failed for build_path.\n");
    return NULL;
  }

  size_t written = (size_t)snprintf(new_path, buffer_size, "%s", path1);
  if (needs_separator) {
    new_path[written++] = '/';
    new_path[written] = '\0';
  }
  snprintf(new_path + written, buffer_size - written, "%s", path2);
  return new_path;
}
