#include "../include/secrets.h"
#include "ctype.h"
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/fanotify.h>
#include <sys/stat.h>
void files_to_check() {
  printf("This are the file to continously monitor");
  int ifd =
      fanotify_init(FAN_CLOEXEC | FAN_CLASS_NOTIF, O_RDONLY | O_LARGEFILE);

  fanotify_mark(fan, FAN_MARK_ADD | FAN_MARK_MOUNT,
                FAN_OPEN | FAN_CLOSE_WRITE | FAN_MODIFY, AT_FDCWD, "/home");

  struct fanotify_event_metadata buf[10];
  ssize_t n = read(fan, buf, sizeof(buf));

  for (struct fanotify_event_metadata *m = buf; FAN_EVENT_OK(m, n);
       m = FAN_EVENT_NEXT(m, n)) {

    if (m->fd == FAN_NOFD)
      continue; /* overflow or error event */

    /* m->fd is a readable fd to the changed file */
    /* Read /proc/self/fd/N to get the path: */
    char path[PATH_MAX];
    char fdpath[64];
    snprintf(fdpath, sizeof(fdpath), "/proc/self/fd/%d", m->fd);
    readlink(fdpath, path, sizeof(path));

    printf("pid=%d fd=%d mask=%llx path=%s\n", m->pid, m->fd, m->mask, path);

    close(m->fd); /* MUST close each event fd */
  }
}
