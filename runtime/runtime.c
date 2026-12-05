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


static void print_number(uint64_t value, int is_signed) {
    if (is_signed)
        fprintf(stderr, "%lld", (long long)value);
    else
        fprintf(stderr, "%llu", (unsigned long long)value);
}

static void panic_start(const char *file, uint32_t line, uint32_t column) {
    fflush(stdout);
    fprintf(stderr, "panic at %s:%u:%u: ", file, line, column);
}

void nili_panic_index(const char *file, uint32_t line, uint32_t column, uint64_t index, int is_signed,
                      uint64_t length) {
    panic_start(file, line, column);
    fputs("index ", stderr);
    print_number(index, is_signed);
    fprintf(stderr, " out of bounds for length %llu\n", (unsigned long long)length);
    exit(101);
}

void nili_panic_slice(const char *file, uint32_t line, uint32_t column, uint64_t start, int start_signed,
                      uint64_t end, int end_signed, uint64_t length) {
    panic_start(file, line, column);
    fputs("slice ", stderr);
    print_number(start, start_signed);
    fputs("..", stderr);
    print_number(end, end_signed);
    fprintf(stderr, " out of bounds for length %llu\n", (unsigned long long)length);
    exit(101);
}
