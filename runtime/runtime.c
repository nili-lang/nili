// the nili runtime. nili build compiles this next to every program,
// so it only uses libc and keeps to plain c11
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

void nili_panic(const char *file, uint32_t line, uint32_t column, const char *message, int64_t length) {
    fflush(stdout);
    fprintf(stderr, "panic at %s:%u:%u: %.*s\n", file, line, column, (int)length, message);
    exit(101);
}
