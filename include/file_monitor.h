#ifndef SASTRA_FILE_MONITOR_H
#define SASTRA_FILE_MONITOR_H

#include <stddef.h>
#include <stdint.h>
#include <sys/inotify.h>

#define FM_MAX_TARGETS 4096
#define FM_MAX_IGNORED 256

typedef enum { FM_TARGET_FILE, FM_TARGET_FOLDER } fm_target_kind_t;

typedef struct {
  int wd;
  fm_target_kind_t kind;
  char watch_dir[4096];
  char match_name[256];
  char display_path[4096];
} fm_watch_entry_t;

typedef struct {
  int ifd;
  uint32_t event_mask;
  fm_watch_entry_t watches[FM_MAX_TARGETS];
  size_t watch_count;
  char ignored_dirs[FM_MAX_IGNORED][256];
  size_t ignored_count;
} fm_monitor_t;

int fm_init(fm_monitor_t *mon, uint32_t event_mask);
int fm_add_ignore_dir(fm_monitor_t *mon, const char *dir_name);
int fm_add_file_watch(fm_monitor_t *mon, const char *file_path);
int fm_add_folder_watch_recursive(fm_monitor_t *mon, const char *root_dir);
int fm_load_config(fm_monitor_t *mon, const char *config_path);
const char *fm_resolve_config_path(char *out_buf, size_t buf_sz);
int fm_run_loop(fm_monitor_t *mon);
void fm_destroy(fm_monitor_t *mon);

#endif /* SASTRA_FILE_MONITOR_H */
