#include "ctype.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <sys/stat.h>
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
  while ((entry = readdir(dir)) != NULL) {
    if (isdigit((unsigned char)entry->d_name[0])) {
      printf("%s \n", entry->d_name);
    }
  }
}
