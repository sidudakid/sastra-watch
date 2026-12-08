#define _POSIX_C_SOURCE 200809L
#include "../include/border.h"
#include "../include/file_monitor.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>

static bool is_all_digits(const char *str) {
  if (str == NULL || *str == '\0') {
    return false;
  }

  for (size_t i = 0; str[i] != '\0'; i++) {
    if (!isdigit((unsigned char)str[i])) {
      return false;
    }
  }
  return true;
}

static void print_proc_snapshot(void) {
  const char *path = "/proc";
  DIR *dir = opendir(path);
  if (dir == NULL) {
    perror("Error loading /proc");
    return;
  }

  printf("sastra watch\n");
  print_header();

  char status_path[PATH_MAX];
  char line[256];
  struct dirent *entry;

  while ((entry = readdir(dir)) != NULL) {
    if (!is_all_digits(entry->d_name)) {
      continue;
    }

    int n = snprintf(status_path, sizeof(status_path), "%s/%s/status", path,
                     entry->d_name);
    if (n < 0 || (size_t)n >= sizeof(status_path)) {
      continue;
    }

    FILE *status_file = fopen(status_path, "r");
    if (status_file == NULL) {
      continue;
    }

    char name[256] = "Unknown Service";
    unsigned int pid = 0;
    unsigned int ppid = 0;
    unsigned int uid = 0;

    while (fgets(line, sizeof(line), status_file) != NULL) {
      if (sscanf(line, "Name: %255[^\n]", name) == 1) {
        continue;
      }
      if (sscanf(line, "Pid: %u", &pid) == 1) {
        continue;
      }
      if (sscanf(line, "PPid: %u", &ppid) == 1) {
        continue;
      }
      if (sscanf(line, "Uid: %u", &uid) == 1) {
        break;
      }
    }
    fclose(status_file);

    print_row(name, pid, uid, ppid);
  }

  closedir(dir);
  print_border();
}

int start_file_monitor(void) {
  char home_conf[PATH_MAX];
  const char *cfg_path = fm_resolve_config_path(home_conf, sizeof(home_conf));
  if (!cfg_path) {
    fprintf(stderr, "No readable .sastra.conf found in ., $HOME/.sastra.conf, "
                    "or /etc/sastra.conf\n");
    return EXIT_FAILURE;
  }

  uint32_t mask = IN_OPEN | IN_MODIFY | IN_ATTRIB | IN_CLOSE_WRITE |
                  IN_CLOSE_NOWRITE | IN_MOVED_TO | IN_MOVED_FROM | IN_CREATE |
                  IN_DELETE;

  fm_monitor_t *monitor = calloc(1, sizeof(*monitor));
  if (!monitor) {
    perror("calloc");
    return EXIT_FAILURE;
  }

  if (fm_init(monitor, mask) != 0) {
    free(monitor);
    return EXIT_FAILURE;
  }

  printf("Loading config: %s\n", cfg_path);
  if (fm_load_config(monitor, cfg_path) != 0) {
    fprintf(stderr, "Failed to load valid watch targets from %s\n", cfg_path);
    fm_destroy(monitor);
    free(monitor);
    return EXIT_FAILURE;
  }

  printf("Active watches: %zu (ignored dir names: %zu)\n", monitor->watch_count,
         monitor->ignored_count);
  printf("Monitoring started...\n");
  fflush(stdout);

  int rc = fm_run_loop(monitor);
  fm_destroy(monitor);
  free(monitor);

  return (rc == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}

int main(void) {
  print_proc_snapshot();
  return start_file_monitor();
}
