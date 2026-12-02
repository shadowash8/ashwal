#include "reload.h"
#include "utils/path.h"
#include "utils/utils.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_DEVICES 100
#define LINE_BUFFER_SIZE 256

static int command_exists(const char *cmd) {
  const char *path_env = getenv("PATH");
  if (!path_env)
    return 0;

  char *path_copy = strdup(path_env);
  if (!path_copy)
    return 0;

  char *saveptr;
  char *dir = strtok_r(path_copy, ":", &saveptr);
  while (dir != NULL) {
    char *full_path = build_path(dir, cmd);
    if (access(full_path, X_OK) == 0) {
      free(full_path);
      free(path_copy);
      return 1;
    }
    free(full_path);
    dir = strtok_r(NULL, ":", &saveptr);
  }
  free(path_copy);
  return 0;
}

typedef struct {
  bool i3;
  bool bspwm;
  bool polybar;
  bool sway;
  bool waybar;
  bool mako;
  bool nvim;
} RunningProcessState;

static bool comm_matches(const char *comm, const char *name) {
  size_t length = strlen(comm);
  while (length > 0 && (comm[length - 1] == '\n' || comm[length - 1] == '\r')) {
    length--;
  }
  return strlen(name) == length && strncmp(comm, name, length) == 0;
}

static RunningProcessState detect_running_processes(void) {
  RunningProcessState state = {0};

  DIR *dir = opendir("/proc");
  if (!dir) {
    return state;
  }

  struct dirent *entry;
  int unresolved = 7;

  while ((entry = readdir(dir)) != NULL && unresolved > 0) {
    char *endptr;
    strtol(entry->d_name, &endptr, 10);
    if (*endptr != '\0') // Not a pid directory
      continue;

    char *path = build_path("/proc", entry->d_name);
    char *comm_path = build_path(path, "comm");
    FILE *file = fopen(comm_path, "r");
    if (file) {
      char comm[LINE_BUFFER_SIZE];
      if (fgets(comm, sizeof(comm), file)) {
        // Match the executable name exactly so processes such as swaybg or
        // i3bar do not trigger a reload of a compositor/window manager.
        if (!state.i3 && comm_matches(comm, "i3")) {
          state.i3 = true;
          unresolved--;
        }
        if (!state.bspwm && comm_matches(comm, "bspwm")) {
          state.bspwm = true;
          unresolved--;
        }
        if (!state.polybar && comm_matches(comm, "polybar")) {
          state.polybar = true;
          unresolved--;
        }
        if (!state.sway && comm_matches(comm, "sway")) {
          state.sway = true;
          unresolved--;
        }
        if (!state.waybar && comm_matches(comm, "waybar")) {
          state.waybar = true;
          unresolved--;
        }
        if (!state.mako && comm_matches(comm, "mako")) {
          state.mako = true;
          unresolved--;
        }
        if (!state.nvim && comm_matches(comm, "nvim")) {
          state.nvim = true;
          unresolved--;
        }
      }
      fclose(file);
    }
    free(path);
    free(comm_path);
  }

  closedir(dir);
  return state;
}

static const char *get_os() {
  static struct utsname sys_info;
  static int initialized = 0;

  if (!initialized) {
    if (uname(&sys_info) == 0) {
      initialized = 1;
    } else {
      // If uname fails, set a default value
      snprintf(sys_info.sysname, sizeof(sys_info.sysname), "%s", "Unknown");
      initialized = 1;
    }
  }

  return sys_info.sysname;
}

static int run_command(char *const argv[]) {
  pid_t pid = fork();
  if (pid == -1) {
    return -1;
  }

  if (pid == 0) {
    execvp(argv[0], argv);
    _exit(127);
  }

  int status = 0;
  while (waitpid(pid, &status, 0) == -1) {
    if (errno != EINTR) {
      return -1;
    }
  }

  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  return -1;
}

static void broadcast_to_terminals(const char *sequences, size_t len) {
  const char *os = get_os();
  glob_t glob_result = {0};
  bool have_glob = false;
  char **devices = NULL;
  int device_count = 0;

  if (strncmp(os, "Darwin", 7) == 0) {
    // macOS: Use /dev/ttys00[0-9]*
    if (glob("/dev/ttys00[0-9]*", 0, NULL, &glob_result) == 0) {
      have_glob = true;
      devices = glob_result.gl_pathv;
      device_count = (int)glob_result.gl_pathc;
    }
  } else if (strncmp(os, "OpenBSD", 8) == 0) {
    // OpenBSD: Use ps command output
    FILE *ps_output =
        popen("ps -o tty | sed -e 1d -e s#^#/dev/# | sort | uniq", "r");
    if (ps_output) {
      char line[LINE_BUFFER_SIZE];
      char temp_devices[MAX_DEVICES][LINE_BUFFER_SIZE];
      device_count = 0;

      while (fgets(line, sizeof(line), ps_output) && device_count < MAX_DEVICES) {
        // Remove newline
        line[strcspn(line, "\n")] = '\0';
        if (strlen(line) > 0) {
          snprintf(temp_devices[device_count], LINE_BUFFER_SIZE, "%s", line);
          device_count++;
        }
      }
      pclose(ps_output);

      // Convert to array of pointers
      if (device_count > 0) {
        devices = malloc((size_t)device_count * sizeof(char *));
        if (devices) {
          for (int i = 0; i < device_count; i++) {
            devices[i] = temp_devices[i];
          }
        } else {
          device_count = 0;
        }
      }
    }
  } else {
    // Linux and other Unix-like systems: Use /dev/pts/[0-9]*
    if (glob("/dev/pts/[0-9]*", 0, NULL, &glob_result) == 0) {
      have_glob = true;
      devices = glob_result.gl_pathv;
      device_count = (int)glob_result.gl_pathc;
    }
  }

  // Send sequences to discovered devices
  if (devices && device_count > 0) {
    for (int i = 0; i < device_count; i++) {
      const char *dev = devices[i];

      // Skip /dev/pts/0 on KDE Plasma
      if (strncmp(dev, "/dev/pts/0", 11) == 0) {
        char *desktop_session = getenv("DESKTOP_SESSION");
        if (desktop_session && strncmp(desktop_session, "plasma", 7) == 0) {
          continue;
        }
      }

      int fd = open(dev, O_WRONLY | O_NOCTTY);
      if (fd != -1) {
        write(fd, sequences, len);
        close(fd);
      }
    }
  }

  if (have_glob) {
    globfree(&glob_result);
  } else if (strncmp(os, "OpenBSD", 8) == 0 && devices) {
    free(devices);
  }
}

void apply_colors_to_apps(const char *out_dir, bool no_reload) {
  if (no_reload) {
    logging(INFO, "Skipping application reload as --no-reload was specified.");
    return;
  }

  logging(INFO, "Applying colors to applications...");

  RunningProcessState running_processes = detect_running_processes();

  char *sequences_path = build_path(out_dir, "sequences");

  // 1. Apply terminal sequences to ALL open terminals
  if (access(sequences_path, F_OK) == 0) {
    FILE *seq_file = fopen(sequences_path, "r");
    if (seq_file) {
      fseek(seq_file, 0, SEEK_END);
      long file_size = ftell(seq_file);
      fseek(seq_file, 0, SEEK_SET);

      char *sequences = malloc(file_size + 1);
      if (sequences) {
        size_t bytes_read = fread(sequences, 1, file_size, seq_file);
        sequences[bytes_read] = '\0';

        // Broadcast to all user PTYs
        broadcast_to_terminals(sequences, bytes_read);

        // Apply to current terminal too
        fprintf(stdout, "%s", sequences);
        fflush(stdout);

        free(sequences);
        logging(INFO, "Applied terminal sequences to all open terminals.");
      } else {
        logging(WARN, "Failed to allocate memory for sequences.");
      }
      fclose(seq_file);
    } else {
      logging(WARN, "Could not open terminal sequences file: %s",
              sequences_path);
    }
  } else {
    logging(WARN, "Terminal sequences file not found: %s", sequences_path);
  }
  free(sequences_path);

  // 2. tty
  char *tty_script_path = build_path(out_dir, "colors-tty.sh");
  char *term_env = getenv("TERM");
  if (term_env && strncmp(term_env, "linux", 6) == 0 &&
      access(tty_script_path, F_OK) == 0) {
    char *command[] = {"sh", tty_script_path, NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Applied TTY colors.");
    } else {
      logging(WARN, "Failed to apply TTY colors.");
    }
  } else {
    logging(INFO,
            "Skipping TTY colors (TERM not 'linux' or script not found).");
  }
  free(tty_script_path);

  // 3. xrdb
  char *xrdb_path = build_path(out_dir, "colors.Xresources");
  if (command_exists("xrdb") && access(xrdb_path, F_OK) == 0) {
    char *command[] = {"xrdb", "-merge", "-quiet", xrdb_path, NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Applied Xresources.");
    } else {
      logging(WARN, "Failed to apply Xresources.");
    }
  }
  free(xrdb_path);

  // 4. i3
  if (command_exists("i3-msg") && running_processes.i3) {
    char *command[] = {"i3-msg", "reload", NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Reloaded i3.");
    } else {
      logging(WARN, "Failed to reload i3.");
    }
  }

  // 5. bspwm
  if (command_exists("bspc") && running_processes.bspwm) {
    char *command[] = {"bspc", "wm", "-r", NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Reloaded bspwm.");
    } else {
      logging(WARN, "Failed to reload bspwm.");
    }
  }

  // 6. polybar
  if (command_exists("polybar") && running_processes.polybar) {
    char *command[] = {"pkill", "-USR1", "polybar", NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Reloaded Polybar.");
    } else {
      logging(WARN, "Failed to reload Polybar.");
    }
  }

  // 7. sway
  if (command_exists("swaymsg") && running_processes.sway) {
    char *command[] = {"swaymsg", "reload", NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Reloaded Sway.");
    } else {
      logging(WARN, "Failed to reload Sway.");
    }
  }

  // 8. waybar
  if (command_exists("waybar") && running_processes.waybar) {
    char *command[] = {"pkill", "-USR2", "waybar", NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Reloaded Waybar.");
    } else {
      logging(WARN, "Failed to reload Waybar.");
    }
  }

  // 9. mako (Wayland notification daemon)
  if (command_exists("makoctl") && running_processes.mako) {
    char *command[] = {"makoctl", "reload", NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Reloaded Mako.");
    } else {
      logging(WARN, "Failed to reload Mako.");
    }
  }

  // 10. nvim (nvim-colo-reload)
  if (command_exists("nvim-colo-reload") && running_processes.nvim) {
    char *command[] = {"nvim-colo-reload", NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Reloaded Neovim colors.");
    } else {
      logging(WARN, "Failed to reload Neovim colors.");
    }
  }

  // 11. termux
  if (command_exists("termux-reload-settings")) {
    char *command[] = {"termux-reload-settings", NULL};
    if (run_command(command) == 0) {
      logging(INFO, "Reloaded Termux settings.");
    } else {
      logging(WARN, "Failed to reload Termux settings.");
    }
  }

  logging(INFO, "Finished applying colors to applications.");
}
