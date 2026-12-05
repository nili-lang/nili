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

void nili_panic_index(const char *file, uint32_t line, uint32_t column, uint64_t index, int is_signed,
                      uint64_t length) {
    fflush(stdout);
    if (is_signed)
        fprintf(stderr, "panic at %s:%u:%u: index %lld out of bounds for length %llu\n", file, line, column,
                (long long)index, (unsigned long long)length);
    else
        fprintf(stderr, "panic at %s:%u:%u: index %llu out of bounds for length %llu\n", file, line, column,
                (unsigned long long)index, (unsigned long long)length);
    exit(101);
}
