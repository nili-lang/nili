// the nili runtime. nili build compiles this next to every program,
// so it only uses libc and keeps to plain c11
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

// String is {ptr, len, cap} in nili too. every string function takes the call's position first,
// a str or a String it only reads comes as ptr and len
typedef struct {
    char *ptr;
    int64_t len;
    int64_t cap;
} NiliString;

static void out_of_memory(const char *file, uint32_t line, uint32_t column) {
    const char message[] = "out of memory";
    nili_panic(file, line, column, message, (int64_t)sizeof(message) - 1);
}

static void reserve(const char *file, uint32_t line, uint32_t column, NiliString *s, int64_t extra) {
    if (s->len + extra <= s->cap)
        return;

    int64_t cap = s->cap < 16 ? 16 : s->cap;
    while (cap < s->len + extra)
        cap *= 2;

    char *grown = realloc(s->ptr, (size_t)cap);
    if (!grown)
        out_of_memory(file, line, column);
    s->ptr = grown;
    s->cap = cap;
}

void nili_string_new(const char *file, uint32_t line, uint32_t column, NiliString *out) {
    (void)file;
    (void)line;
    (void)column;
    *out = (NiliString){0};
}

void nili_string_push(const char *file, uint32_t line, uint32_t column, NiliString *s, const char *ptr,
                      int64_t len) {
    if (len == 0)
        return;
    // the bytes may be the string's own, so they are found again after growing
    int64_t offset = ptr >= s->ptr && ptr < s->ptr + s->len ? ptr - s->ptr : -1;
    reserve(file, line, column, s, len);
    memmove(s->ptr + s->len, offset >= 0 ? s->ptr + offset : ptr, (size_t)len);
    s->len += len;
}

void nili_string_from(const char *file, uint32_t line, uint32_t column, NiliString *out, const char *ptr,
                      int64_t len) {
    *out = (NiliString){0};
    nili_string_push(file, line, column, out, ptr, len);
}

void nili_string_clone(const char *file, uint32_t line, uint32_t column, NiliString *out, const char *ptr,
                       int64_t len) {
    nili_string_from(file, line, column, out, ptr, len);
}

void nili_string_push_char(const char *file, uint32_t line, uint32_t column, NiliString *s, uint32_t c) {
    char bytes[4];
    int64_t count;
    if (c < 0x80) {
        bytes[0] = (char)c;
        count = 1;
    } else if (c < 0x800) {
        bytes[0] = (char)(0xC0 | (c >> 6));
        bytes[1] = (char)(0x80 | (c & 0x3F));
        count = 2;
    } else if (c < 0x10000) {
        bytes[0] = (char)(0xE0 | (c >> 12));
        bytes[1] = (char)(0x80 | ((c >> 6) & 0x3F));
        bytes[2] = (char)(0x80 | (c & 0x3F));
        count = 3;
    } else {
        bytes[0] = (char)(0xF0 | (c >> 18));
        bytes[1] = (char)(0x80 | ((c >> 12) & 0x3F));
        bytes[2] = (char)(0x80 | ((c >> 6) & 0x3F));
        bytes[3] = (char)(0x80 | (c & 0x3F));
        count = 4;
    }
    nili_string_push(file, line, column, s, bytes, count);
}

// the byte offset of the first match, or -1
int64_t nili_string_find(const char *file, uint32_t line, uint32_t column, const char *ptr, int64_t len,
                         const char *needle, int64_t needle_len) {
    (void)file;
    (void)line;
    (void)column;
    for (int64_t i = 0; i + needle_len <= len; i++) {
        if (memcmp(ptr + i, needle, (size_t)needle_len) == 0)
            return i;
    }
    return -1;
}

int64_t nili_string_contains(const char *file, uint32_t line, uint32_t column, const char *ptr, int64_t len,
                             const char *needle, int64_t needle_len) {
    return nili_string_find(file, line, column, ptr, len, needle, needle_len) >= 0;
}

// shortcut: start and end count bytes and may cut a multi byte char in half, a char aware slice comes with iterators
void nili_string_slice(const char *file, uint32_t line, uint32_t column, NiliString *out, const char *ptr,
                       int64_t len, int64_t start, int64_t end) {
    if (start < 0 || end < start || end > len)
        nili_panic_slice(file, line, column, (uint64_t)start, 1, (uint64_t)end, 1, (uint64_t)len);
    nili_string_from(file, line, column, out, ptr + start, end - start);
}
