#include "../include/border.h"
#include <stdio.h>
#define NAME_W 20

#define NUM_W 7

void print_border(void) {
  const int widths[] = {NAME_W, NUM_W, NUM_W, NUM_W};

  for (int col = 0; col < 4; col++) {
    putchar('+');
    for (int i = 0; i < widths[col] + 2; i++) /* +2 for side spaces */
      putchar('-');
  }
  puts("+");
}

void print_header(void) {
  print_border();
  printf("| %-*s | %-*s | %-*s | %-*s |\n", NAME_W, "NAME", NUM_W, "PID", NUM_W,
         "PPID", NUM_W, "UID");
  print_border();
}

void print_row(const char *name, unsigned int pid, unsigned int uid,
               unsigned int ppid) {
  printf("| %-*.*s | %-*u | %-*u | %-*u |\n", NAME_W, NAME_W, name, NUM_W, pid,
         NUM_W, ppid, NUM_W, uid);
}
