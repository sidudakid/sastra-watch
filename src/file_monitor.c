#define _POSIX_C_SOURCE 200809L
#include "../include/file_monitor.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#define FM_BUF_LEN (64 * (sizeof(struct inotify_event) + NAME_MAX + 1))
#define ANSI_RED_BOLD "\033[1;31m"
#define ANSI_RESET "\033[0m"

static char *fm_trim_ws(char *s) {
  while (*s && isspace((unsigned char)*s)) {
    s++;
  }
  size_t len = strlen(s);
  while (len > 0 && isspace((unsigned char)s[len - 1])) {
    s[--len] = '\0';
  }
  return s;
}

static void fm_strip_trailing_slash(char *path) {
  size_t len = strlen(path);
  while (len > 1 && path[len - 1] == '/') {
    path[--len] = '\0';
  }
}

static int fm_split_parent_and_base(const char *full_path, char *parent_out,
                                    size_t parent_sz, char *base_out,
                                    size_t base_sz) {
  char copy[PATH_MAX];
  size_t len = strlen(full_path);
  if (len == 0 || len >= sizeof(copy)) {
    return -1;
  }
  memcpy(copy, full_path, len + 1);
  fm_strip_trailing_slash(copy);

  char *slash = strrchr(copy, '/');
  if (!slash) {
    if (snprintf(parent_out, parent_sz, ".") >= (int)parent_sz ||
        snprintf(base_out, base_sz, "%s", copy) >= (int)base_sz) {
      return -1;
    }
    return 0;
  }

  if (slash[1] == '\0') {
    return -1;
  }

  if (slash == copy) {
    if (snprintf(parent_out, parent_sz, "/") >= (int)parent_sz) {
      return -1;
    }
  } else {
    *slash = '\0';
    if (snprintf(parent_out, parent_sz, "%s", copy) >= (int)parent_sz) {
      return -1;
    }
  }

  if (snprintf(base_out, base_sz, "%s", slash + 1) >= (int)base_sz) {
    return -1;
  }
  return 0;
}

static int fm_is_ignored_dir(const fm_monitor_t *mon, const char *name) {
  for (size_t i = 0; i < mon->ignored_count; i++) {
    if (strcmp(name, mon->ignored_dirs[i]) == 0) {
      return 1;
    }
  }
  return 0;
}

static int fm_register_folder_once(fm_monitor_t *mon, const char *dir_path) {
  for (size_t i = 0; i < mon->watch_count; i++) {
    if (mon->watches[i].kind == FM_TARGET_FOLDER &&
        strcmp(mon->watches[i].display_path, dir_path) == 0) {
      return 0;
    }
  }

  if (mon->watch_count >= FM_MAX_TARGETS) {
    fprintf(stderr, "Warning: max watch limit (%d) reached, skipping '%s'\n",
            FM_MAX_TARGETS, dir_path);
    return -1;
  }

  int wd = inotify_add_watch(mon->ifd, dir_path, mon->event_mask);
  if (wd < 0) {
    fprintf(stderr, "Warning: could not watch folder '%s': %s\n", dir_path,
            strerror(errno));
    return -1;
  }

  fm_watch_entry_t entry;
  memset(&entry, 0, sizeof(entry));
  entry.wd = wd;
  entry.kind = FM_TARGET_FOLDER;
  snprintf(entry.watch_dir, sizeof(entry.watch_dir), "%s", dir_path);
  snprintf(entry.display_path, sizeof(entry.display_path), "%s", dir_path);
  fm_strip_trailing_slash(entry.display_path);

  mon->watches[mon->watch_count++] = entry;
  return 0;
}

static const fm_watch_entry_t *fm_find_watch(const fm_monitor_t *mon, int wd) {
  for (size_t i = 0; i < mon->watch_count; i++) {
    if (mon->watches[i].wd == wd) {
      return &mon->watches[i];
    }
  }
  return NULL;
}

static int fm_is_red_alert_mask(uint32_t mask) {
  return (mask & (IN_MODIFY | IN_CLOSE_WRITE | IN_MOVED_TO | IN_MOVED_FROM |
                  IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF |
                  IN_ATTRIB)) != 0;
}

static void fm_print_mask_to_stream(FILE *out, uint32_t mask) {
  if (mask & IN_OPEN)
    fprintf(out, " IN_OPEN");
  if (mask & IN_MODIFY)
    fprintf(out, " IN_MODIFY");
  if (mask & IN_ATTRIB)
    fprintf(out, " IN_ATTRIB");
  if (mask & IN_CLOSE_WRITE)
    fprintf(out, " IN_CLOSE_WRITE");
  if (mask & IN_CLOSE_NOWRITE)
    fprintf(out, " IN_CLOSE_NOWRITE");
  if (mask & IN_MOVED_TO)
    fprintf(out, " IN_MOVED_TO");
  if (mask & IN_MOVED_FROM)
    fprintf(out, " IN_MOVED_FROM");
  if (mask & IN_CREATE)
    fprintf(out, " IN_CREATE");
  if (mask & IN_DELETE)
    fprintf(out, " IN_DELETE");
  if (mask & IN_DELETE_SELF)
    fprintf(out, " IN_DELETE_SELF");
  if (mask & IN_MOVE_SELF)
    fprintf(out, " IN_MOVE_SELF");
  if (mask & IN_IGNORED)
    fprintf(out, " IN_IGNORED");
}

static void fm_emit_event(const char *scope, const char *target_path,
                          uint32_t mask) {
  int red = fm_is_red_alert_mask(mask);
  int use_color = red && (isatty(STDOUT_FILENO) == 1);

  if (use_color) {
    fputs(ANSI_RED_BOLD, stdout);
  }

  if (red) {
    printf("[RED ALERT] [%s] %s:", scope, target_path);
  } else {
    printf("[%s] %s:", scope, target_path);
  }

  fm_print_mask_to_stream(stdout, mask);

  if (use_color) {
    fputs(ANSI_RESET, stdout);
  }

  putchar('\n');
  fflush(stdout);
}

int fm_init(fm_monitor_t *mon, uint32_t event_mask) {
  if (!mon) {
    return -1;
  }
  memset(mon, 0, sizeof(*mon));
  mon->ifd = inotify_init1(IN_CLOEXEC);
  if (mon->ifd < 0) {
    perror("inotify_init1");
    return -1;
  }
  mon->event_mask = event_mask;
  return 0;
}

int fm_add_ignore_dir(fm_monitor_t *mon, const char *dir_name) {
  if (!mon || !dir_name || *dir_name == '\0') {
    return -1;
  }
  for (size_t i = 0; i < mon->ignored_count; i++) {
    if (strcmp(mon->ignored_dirs[i], dir_name) == 0) {
      return 0;
    }
  }
  if (mon->ignored_count >= FM_MAX_IGNORED) {
    fprintf(stderr, "Warning: ignore list full, skipping '%s'\n", dir_name);
    return -1;
  }
  snprintf(mon->ignored_dirs[mon->ignored_count],
           sizeof(mon->ignored_dirs[mon->ignored_count]), "%s", dir_name);
  fm_strip_trailing_slash(mon->ignored_dirs[mon->ignored_count]);
  mon->ignored_count++;
  return 0;
}

int fm_add_file_watch(fm_monitor_t *mon, const char *file_path) {
  if (!mon || !file_path || *file_path == '\0') {
    return -1;
  }
  if (mon->watch_count >= FM_MAX_TARGETS) {
    fprintf(stderr, "Warning: max watch limit (%d) reached\n", FM_MAX_TARGETS);
    return -1;
  }

  fm_watch_entry_t entry;
  memset(&entry, 0, sizeof(entry));
  entry.kind = FM_TARGET_FILE;
  snprintf(entry.display_path, sizeof(entry.display_path), "%s", file_path);
  fm_strip_trailing_slash(entry.display_path);

  if (fm_split_parent_and_base(entry.display_path, entry.watch_dir,
                               sizeof(entry.watch_dir), entry.match_name,
                               sizeof(entry.match_name)) != 0) {
    fprintf(stderr, "Warning: invalid file path '%s'\n", file_path);
    return -1;
  }

  int wd = inotify_add_watch(mon->ifd, entry.watch_dir, mon->event_mask);
  if (wd < 0) {
    fprintf(stderr, "Warning: could not watch file '%s' (via '%s'): %s\n",
            entry.display_path, entry.watch_dir, strerror(errno));
    return -1;
  }

  entry.wd = wd;
  mon->watches[mon->watch_count++] = entry;
  printf("Watching file: %s\n", entry.display_path);
  return 0;
}

int fm_add_folder_watch_recursive(fm_monitor_t *mon, const char *root_dir) {
  if (!mon || !root_dir || *root_dir == '\0') {
    return -1;
  }

  char clean_root[PATH_MAX];
  if (snprintf(clean_root, sizeof(clean_root), "%s", root_dir) >=
      (int)sizeof(clean_root)) {
    fprintf(stderr, "Warning: folder path too long: %s\n", root_dir);
    return -1;
  }
  fm_strip_trailing_slash(clean_root);

  if (fm_register_folder_once(mon, clean_root) != 0) {
    return -1;
  }

  DIR *dir = opendir(clean_root);
  if (!dir) {
    fprintf(stderr, "Warning: opendir failed for '%s': %s\n", clean_root,
            strerror(errno));
    return 0;
  }

  struct dirent *ent;
  while ((ent = readdir(dir)) != NULL) {
    if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
      continue;
    }
    if (fm_is_ignored_dir(mon, ent->d_name)) {
      continue;
    }

    char child_path[PATH_MAX];
    int n =
        snprintf(child_path, sizeof(child_path), "%s/%s",
                 strcmp(clean_root, "/") == 0 ? "" : clean_root, ent->d_name);
    if (n < 0 || (size_t)n >= sizeof(child_path)) {
      continue;
    }

    struct stat st;
    if (lstat(child_path, &st) == 0 && S_ISDIR(st.st_mode)) {
      fm_add_folder_watch_recursive(mon, child_path);
    }
  }

  closedir(dir);
  return 0;
}

const char *fm_resolve_config_path(char *out_buf, size_t buf_sz) {
  const char *candidates[4] = {0};
  int count = 0;

  candidates[count++] = ".sastra.conf";

  const char *home = getenv("HOME");
  if (home && *home) {
    int n = snprintf(out_buf, buf_sz, "%s/.sastra.conf", home);
    if (n > 0 && (size_t)n < buf_sz) {
      candidates[count++] = out_buf;
    }
  }

  candidates[count++] = "/etc/sastra.conf";

  for (int i = 0; i < count; i++) {
    if (access(candidates[i], R_OK) == 0) {
      return candidates[i];
    }
  }
  return NULL;
}

int fm_load_config(fm_monitor_t *mon, const char *config_path) {
  if (!mon || !config_path) {
    return -1;
  }

  FILE *fp = fopen(config_path, "r");
  if (!fp) {
    perror("fopen");
    return -1;
  }

  enum { SEC_NONE, SEC_FILES, SEC_FOLDERS, SEC_IGNORE } section = SEC_NONE;
  char line[PATH_MAX + 64];

  while (fgets(line, sizeof(line), fp) != NULL) {
    char *comment = strchr(line, '#');
    if (comment)
      *comment = '\0';
    comment = strchr(line, ';');
    if (comment)
      *comment = '\0';

    char *s = fm_trim_ws(line);
    if (*s == '\0') {
      continue;
    }

    if (strcmp(s, "[files]") == 0) {
      section = SEC_FILES;
      continue;
    }
    if (strcmp(s, "[folders]") == 0) {
      section = SEC_FOLDERS;
      continue;
    }
    if (strcmp(s, "[ignore]") == 0) {
      section = SEC_IGNORE;
      continue;
    }
    if (s[0] == '[') {
      fprintf(stderr, "Warning: unknown section %s\n", s);
      section = SEC_NONE;
      continue;
    }

    switch (section) {
    case SEC_FILES:
      fm_add_file_watch(mon, s);
      break;
    case SEC_FOLDERS:
      fm_add_folder_watch_recursive(mon, s);
      break;
    case SEC_IGNORE:
      fm_add_ignore_dir(mon, s);
      break;
    default:
      fprintf(stderr, "Warning: entry outside section ignored: %s\n", s);
      break;
    }
  }

  fclose(fp);
  return (mon->watch_count > 0) ? 0 : -1;
}

int fm_run_loop(fm_monitor_t *mon) {
  if (!mon || mon->ifd < 0) {
    return -1;
  }

  _Alignas(struct inotify_event) char buffer[FM_BUF_LEN];
  fflush(stdout);

  for (;;) {
    ssize_t length = read(mon->ifd, buffer, sizeof(buffer));
    if (length < 0) {
      if (errno == EINTR) {
        continue;
      }
      perror("read");
      return -1;
    }
    if (length == 0) {
      break;
    }

    size_t i = 0;
    while (i < (size_t)length) {
      const struct inotify_event *event =
          (const struct inotify_event *)(buffer + i);
      const fm_watch_entry_t *w = fm_find_watch(mon, event->wd);

      if (w != NULL) {
        if (w->kind == FM_TARGET_FILE) {
          if (event->len > 0 && strcmp(event->name, w->match_name) == 0) {
            uint32_t effective_mask = event->mask;
            if (strcmp(w->display_path, "/etc/passwd") == 0 ||
                strcmp(w->display_path, "/etc/shadow") == 0) {
              effective_mask &= ~(IN_OPEN | IN_CLOSE_NOWRITE);
            }

            if (effective_mask != 0) {
              fm_emit_event("FILE", w->display_path, effective_mask);
            }
          }
        } else {
          char full_event_path[PATH_MAX];
          if (event->len > 0) {
            int n = snprintf(
                full_event_path, sizeof(full_event_path), "%s/%s",
                strcmp(w->display_path, "/") == 0 ? "" : w->display_path,
                event->name);
            if (n < 0 || (size_t)n >= sizeof(full_event_path)) {
              snprintf(full_event_path, sizeof(full_event_path), "%s",
                       w->display_path);
            }
          } else {
            snprintf(full_event_path, sizeof(full_event_path), "%s",
                     w->display_path);
          }

          fm_emit_event("FOLDER", full_event_path, event->mask);

          if ((event->mask & IN_ISDIR) &&
              (event->mask & (IN_CREATE | IN_MOVED_TO)) &&
              !fm_is_ignored_dir(mon, event->name)) {
            fm_add_folder_watch_recursive(mon, full_event_path);
          }
        }
      }

      i += sizeof(struct inotify_event) + event->len;
    }
  }

  return 0;
}

void fm_destroy(fm_monitor_t *mon) {
  if (!mon) {
    return;
  }
  if (mon->ifd >= 0) {
    for (size_t i = 0; i < mon->watch_count; i++) {
      inotify_rm_watch(mon->ifd, mon->watches[i].wd);
    }
    close(mon->ifd);
    mon->ifd = -1;
  }
  mon->watch_count = 0;
}
