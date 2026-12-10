#include "../include/border.h"
#include "../include/secrets.h"
#include "ctype.h"
#include <ctype.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/stat.h>
bool is_all_digits(const char *str) {
  if (str == NULL || *str == '\0')
    return false;

  for (int i = 0; str[i] != '\0'; i++) {
    if (!isdigit((unsigned char)str[i])) {
      return false;
    }
  }
  return true;
}
int main() {
  char *path = "/proc";
  DIR *dir = opendir(path);
  printf("sastra watch \n");
  if (dir == NULL) {
    perror("Error Loading the directory");
    return 1;
  }
  struct dirent *entry;
  struct stat info;
  char full_path[1024];
  print_header();
  char buffer[1024];
  char line[256];
  char name[256] = "Unkown Service";
  unsigned int pid;
  unsigned int ppid;
  unsigned int uid;
  while ((entry = readdir(dir)) != NULL) {
    // if (isdigit((unsigned char)entry->d_name[0])) {
    if (!is_all_digits(entry->d_name))
      continue;

    snprintf(buffer, sizeof(buffer), "%s/%s/status", path, entry->d_name);
    FILE *status_file = fopen(buffer, "r");
    if (status_file == NULL) {
      perror("error");
      continue;
    }
    while (fgets(line, sizeof(line), status_file)) {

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
  files_to_check();
}
