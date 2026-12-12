#ifndef NILI_PLATFORM_H
#define NILI_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

// what differs between linux, macos and windows, everything else is plain c11

// stdout and stderr keep their bytes, and a windows console shows utf-8
void platform_init(void);
// the c compiler and its first flags for linking a program, and what a program's file name ends in
const char *const *platform_link_command(size_t *count);
const char *platform_exe_suffix(void);
bool platform_is_separator(char c);
// runs argv[0] with argv and waits, 0 when it exited with 0
int platform_run(const char **argv);
// where temp files go, and a new file in dir that nobody else has. path gets its name
const char *platform_temp_dir(void);
FILE *platform_create_new(char *path, size_t length, const char *dir, const char *suffix);
bool platform_color_terminal(void);

#endif
