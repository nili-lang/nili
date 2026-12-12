// the nili runtime. nili build compiles this next to every program,
// so it only uses libc and keeps to plain c11
#include <errno.h>
#include <float.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// windows hands programs text in its own code page, nili wants utf-8 everywhere
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <shellapi.h>

static char *utf8_from_wide(const wchar_t *wide) {
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
    char *text = size > 0 ? malloc((size_t)size) : NULL;
    if (text)
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, size, NULL, NULL);
    return text;
}

static wchar_t *wide_from_utf8(const char *text) {
    int size = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    wchar_t *wide = size > 0 ? malloc((size_t)size * sizeof(wchar_t)) : NULL;
    if (wide)
        MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, size);
    return wide;
}

static FILE *open_file(const char *path, const char *mode) {
    wchar_t *wide_path = wide_from_utf8(path);
    wchar_t *wide_mode = wide_from_utf8(mode);
    FILE *file = wide_path && wide_mode ? _wfopen(wide_path, wide_mode) : NULL;
    if (!wide_path || !wide_mode)
        errno = ENOMEM;
    free(wide_path);
    free(wide_mode);
    return file;
}

// the arguments again as utf-8, and stdio that keeps every byte like on linux
static char **platform_args(int32_t *count, char **values) {
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    int wide_count;
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &wide_count);
    char **args = wide ? calloc((size_t)wide_count + 1, sizeof(char *)) : NULL;
    for (int i = 0; args && i < wide_count; i++) {
        if (!(args[i] = utf8_from_wide(wide[i]))) {
            free(args);
            args = NULL;
        }
    }
    LocalFree(wide);
    if (!args)
        return values;
    *count = wide_count;
    return args;
}
#else
static FILE *open_file(const char *path, const char *mode) {
    return fopen(path, mode);
}

static char **platform_args(int32_t *count, char **values) {
    (void)count;
    return values;
}
#endif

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

// a nul ended string from c, a null pointer gives an empty one
void nili_string_from_c(const char *file, uint32_t line, uint32_t column, NiliString *out, const char *text) {
    nili_string_from(file, line, column, out, text ? text : "", text ? (int64_t)strlen(text) : 0);
}

// a nul ended copy of a str for a c function, freed after the call
char *nili_c_text(const char *file, uint32_t line, uint32_t column, const char *ptr, int64_t len) {
    char *text = malloc((size_t)len + 1);
    if (!text)
        out_of_memory(file, line, column);
    if (len > 0)
        memcpy(text, ptr, (size_t)len);
    text[len] = '\0';
    return text;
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

// the layouts of Option and Result in nili: the tag, then every variant's values one after another.
// None and Ok are 0, Some and Err are 1
typedef struct {
    int64_t tag;
    int64_t value;
} NiliOptionInt;

typedef struct {
    int64_t tag;
    NiliString value;
} NiliOptionString;

typedef struct {
    int64_t tag;
    NiliString ok;
    NiliString err;
} NiliResultString;

typedef struct {
    int64_t tag;
    int64_t ok;
    NiliString err;
} NiliResultInt;

static int64_t find(const char *ptr, int64_t len, const char *needle, int64_t needle_len) {
    for (int64_t i = 0; i + needle_len <= len; i++) {
        if (memcmp(ptr + i, needle, (size_t)needle_len) == 0)
            return i;
    }
    return -1;
}

// the byte offset of the first match
void nili_string_find(const char *file, uint32_t line, uint32_t column, NiliOptionInt *out, const char *ptr,
                      int64_t len, const char *needle, int64_t needle_len) {
    (void)file;
    (void)line;
    (void)column;
    int64_t at = find(ptr, len, needle, needle_len);
    *out = (NiliOptionInt){.tag = at >= 0, .value = at >= 0 ? at : 0};
}

int64_t nili_string_contains(const char *file, uint32_t line, uint32_t column, const char *ptr, int64_t len,
                             const char *needle, int64_t needle_len) {
    (void)file;
    (void)line;
    (void)column;
    return find(ptr, len, needle, needle_len) >= 0;
}

// shortcut: start and end count bytes and may cut a multi byte char in half, a char aware slice comes with iterators
void nili_string_slice(const char *file, uint32_t line, uint32_t column, NiliString *out, const char *ptr,
                       int64_t len, int64_t start, int64_t end) {
    if (start < 0 || end < start || end > len)
        nili_panic_slice(file, line, column, (uint64_t)start, 1, (uint64_t)end, 1, (uint64_t)len);
    nili_string_from(file, line, column, out, ptr + start, end - start);
}

static int32_t arg_count;
static char **arg_values;

// the c main hands these over before anything else runs
void nili_set_args(int32_t count, char **values) {
    arg_values = platform_args(&count, values);
    arg_count = count;
}

int64_t nili_arg_count(const char *file, uint32_t line, uint32_t column) {
    (void)file;
    (void)line;
    (void)column;
    return arg_count;
}

// arg(0) is the program itself, like in c
void nili_arg(const char *file, uint32_t line, uint32_t column, NiliString *out, int64_t index) {
    if (index < 0 || index >= arg_count)
        nili_panic_index(file, line, column, (uint64_t)index, 1, (uint64_t)arg_count);
    nili_string_from(file, line, column, out, arg_values[index], (int64_t)strlen(arg_values[index]));
}

// None at the end of input. the newline is dropped, a \r before it too
void nili_read_line(const char *file, uint32_t line, uint32_t column, NiliOptionString *out) {
    *out = (NiliOptionString){0};
    fflush(stdout);

    int c = getchar();
    if (c == EOF)
        return;

    out->tag = 1;
    while (c != EOF && c != '\n') {
        char byte = (char)c;
        nili_string_push(file, line, column, &out->value, &byte, 1);
        c = getchar();
    }
    if (out->value.len > 0 && out->value.ptr[out->value.len - 1] == '\r')
        out->value.len--;
}

// text comes as ptr and len, c wants it ending in a zero byte
static char *c_string(const char *file, uint32_t line, uint32_t column, const char *ptr, int64_t len) {
    char *path = malloc((size_t)len + 1);
    if (!path)
        out_of_memory(file, line, column);
    memcpy(path, ptr, (size_t)len);
    path[len] = '\0';
    return path;
}

// "cannot <what> <path>: <reason>" as an owned String
static NiliString io_error(const char *file, uint32_t line, uint32_t column, const char *what, const char *path) {
    const char *reason = strerror(errno);
    NiliString message = {0};
    nili_string_push(file, line, column, &message, "cannot ", 7);
    nili_string_push(file, line, column, &message, what, (int64_t)strlen(what));
    nili_string_push(file, line, column, &message, " ", 1);
    nili_string_push(file, line, column, &message, path, (int64_t)strlen(path));
    nili_string_push(file, line, column, &message, ": ", 2);
    nili_string_push(file, line, column, &message, reason, (int64_t)strlen(reason));
    return message;
}

void nili_read_file(const char *file, uint32_t line, uint32_t column, NiliResultString *out, const char *path_ptr,
                    int64_t path_len) {
    *out = (NiliResultString){0};
    char *path = c_string(file, line, column, path_ptr, path_len);
    FILE *f = open_file(path, "rb");
    if (!f) {
        out->tag = 1;
        out->err = io_error(file, line, column, "open", path);
        free(path);
        return;
    }

    char buffer[4096];
    size_t got;
    while ((got = fread(buffer, 1, sizeof(buffer), f)) > 0)
        nili_string_push(file, line, column, &out->ok, buffer, (int64_t)got);

    if (ferror(f)) {
        free(out->ok.ptr);
        out->ok = (NiliString){0};
        out->tag = 1;
        out->err = io_error(file, line, column, "read", path);
    }
    fclose(f);
    free(path);
}

// Ok holds how many bytes were written
void nili_write_file(const char *file, uint32_t line, uint32_t column, NiliResultInt *out, const char *path_ptr,
                     int64_t path_len, const char *text, int64_t text_len) {
    *out = (NiliResultInt){0};
    char *path = c_string(file, line, column, path_ptr, path_len);
    FILE *f = open_file(path, "wb");
    bool failed = !f || fwrite(text, 1, (size_t)text_len, f) != (size_t)text_len;
    // fclose flushes, so a full disk can show up only here
    if (f && fclose(f) != 0)
        failed = true;

    if (failed) {
        out->tag = 1;
        out->err = io_error(file, line, column, f ? "write" : "open", path);
    } else {
        out->ok = text_len;
    }
    free(path);
}

typedef struct {
    int64_t tag;
    double value;
} NiliOptionFloat;

// the whole text has to be the number, no spaces around it
void nili_parse_int(const char *file, uint32_t line, uint32_t column, NiliOptionInt *out, const char *ptr,
                    int64_t len) {
    (void)file;
    (void)line;
    (void)column;
    *out = (NiliOptionInt){0};

    int64_t i = 0;
    bool negative = len > 0 && (ptr[0] == '-' || ptr[0] == '+');
    if (negative)
        i = 1;
    negative = negative && ptr[0] == '-';
    if (i == len)
        return;

    // counting down from zero reaches the smallest int, which has no positive twin
    int64_t value = 0;
    for (; i < len; i++) {
        if (ptr[i] < '0' || ptr[i] > '9')
            return;
        int digit = ptr[i] - '0';
        if (value < (INT64_MIN + digit) / 10)
            return;
        value = value * 10 - digit;
    }
    if (!negative && value == INT64_MIN)
        return;

    out->tag = 1;
    out->value = negative ? value : -value;
}

void nili_parse_float(const char *file, uint32_t line, uint32_t column, NiliOptionFloat *out, const char *ptr,
                      int64_t len) {
    *out = (NiliOptionFloat){0};
    if (len == 0 || ptr[0] == ' ' || ptr[0] == '\t' || ptr[0] == '\n')
        return;

    char *text = c_string(file, line, column, ptr, len);
    char *end;
    errno = 0;
    double value = strtod(text, &end);
    // arm sees a number that rounds up to the smallest normal float as too small, x86 does not.
    // nili goes with x86 everywhere
    bool in_range = errno == 0 || value == DBL_MIN || value == -DBL_MIN;
    bool whole = end == text + len && in_range;
    free(text);
    if (whole) {
        out->tag = 1;
        out->value = value;
    }
}

// the shortest text that reads back as the same double, with .0 on whole numbers so it still looks like a float.
// buffer holds at least 32 bytes, the length is returned
int64_t nili_format_float(char *buffer, double value) {
    // a nan may carry a sign bit, which printf shows as -nan
    if (value != value) {
        memcpy(buffer, "nan", 4);
        return 3;
    }

    int length = 0;
    for (int digits = 15; digits <= 17; digits++) {
        length = snprintf(buffer, 32, "%.*g", digits, value);
        if (strtod(buffer, NULL) == value)
            break;
    }

    bool plain = true;
    for (int i = 0; i < length; i++) {
        char c = buffer[i];
        if (c == '.' || c == 'e' || c == 'n' || c == 'i')
            plain = false;
    }
    if (plain) {
        buffer[length++] = '.';
        buffer[length++] = '0';
        buffer[length] = '\0';
    }
    return length;
}

void nili_to_string_int(const char *file, uint32_t line, uint32_t column, NiliString *out, int64_t value) {
    char buffer[32];
    int length = snprintf(buffer, sizeof(buffer), "%lld", (long long)value);
    nili_string_from(file, line, column, out, buffer, length);
}

void nili_to_string_uint(const char *file, uint32_t line, uint32_t column, NiliString *out, uint64_t value) {
    char buffer[32];
    int length = snprintf(buffer, sizeof(buffer), "%llu", (unsigned long long)value);
    nili_string_from(file, line, column, out, buffer, length);
}

void nili_to_string_float(const char *file, uint32_t line, uint32_t column, NiliString *out, double value) {
    char buffer[32];
    int64_t length = nili_format_float(buffer, value);
    nili_string_from(file, line, column, out, buffer, length);
}

void nili_to_string_bool(const char *file, uint32_t line, uint32_t column, NiliString *out, int64_t value) {
    nili_string_from(file, line, column, out, value ? "true" : "false", value ? 4 : 5);
}

void nili_to_string_char(const char *file, uint32_t line, uint32_t column, NiliString *out, uint32_t value) {
    *out = (NiliString){0};
    nili_string_push_char(file, line, column, out, value);
}

// Vec is {ptr, len, cap} with items of size bytes, the compiler stores and loads the items itself
typedef struct {
    char *ptr;
    int64_t len;
    int64_t cap;
} NiliVec;

static void vec_reserve(const char *file, uint32_t line, uint32_t column, NiliVec *v, int64_t size, int64_t extra) {
    if (v->len + extra <= v->cap)
        return;

    int64_t cap = v->cap < 4 ? 4 : v->cap;
    while (cap < v->len + extra)
        cap *= 2;
    if (size > 0 && cap > INT64_MAX / size)
        out_of_memory(file, line, column);

    // items of size 0 still get a real pointer
    size_t bytes = (size_t)(cap * size);
    char *grown = realloc(v->ptr, bytes > 0 ? bytes : 1);
    if (!grown)
        out_of_memory(file, line, column);
    v->ptr = grown;
    v->cap = cap;
}

// makes room at the end and returns where the new item goes
char *nili_vec_push(const char *file, uint32_t line, uint32_t column, NiliVec *v, int64_t size) {
    vec_reserve(file, line, column, v, size, 1);
    return v->ptr + v->len++ * size;
}

// one unicode scalar from utf-8 at text, a broken sequence gives U+FFFD and moves one byte
static uint32_t decode_char(const unsigned char *text, int64_t left, int64_t *used) {
    unsigned char first = text[0];
    int64_t count = first < 0x80 ? 1 : (first & 0xE0) == 0xC0 ? 2 : (first & 0xF0) == 0xE0 ? 3 : (first & 0xF8) == 0xF0 ? 4 : 0;
    uint32_t c = count == 1 ? first : count == 2 ? first & 0x1F : count == 3 ? first & 0x0F : first & 0x07;
    *used = 1;
    if (count == 0 || count > left)
        return 0xFFFD;
    for (int64_t i = 1; i < count; i++) {
        if ((text[i] & 0xC0) != 0x80)
            return 0xFFFD;
        c = (c << 6) | (text[i] & 0x3F);
    }

    // overlong forms, surrogates and values past the last scalar are not real chars
    uint32_t smallest = count == 2 ? 0x80 : count == 3 ? 0x800 : count == 4 ? 0x10000 : 0;
    if (c < smallest || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000))
        return 0xFFFD;
    *used = count;
    return c;
}

void nili_string_chars(const char *file, uint32_t line, uint32_t column, NiliVec *out, const char *ptr, int64_t len) {
    *out = (NiliVec){0};
    for (int64_t i = 0; i < len;) {
        int64_t used;
        uint32_t c = decode_char((const unsigned char *)ptr + i, len - i, &used);
        memcpy(nili_vec_push(file, line, column, out, sizeof(uint32_t)), &c, sizeof(c));
        i += used;
    }
}

void nili_string_bytes(const char *file, uint32_t line, uint32_t column, NiliVec *out, const char *ptr, int64_t len) {
    *out = (NiliVec){0};
    if (len == 0)
        return;
    vec_reserve(file, line, column, out, 1, len);
    memcpy(out->ptr, ptr, (size_t)len);
    out->len = len;
}

// 1 and the last item in out, or 0 when the vec is empty
int64_t nili_vec_pop(NiliVec *v, int64_t size, char *out) {
    if (v->len == 0)
        return 0;
    v->len--;
    memcpy(out, v->ptr + v->len * size, (size_t)size);
    return 1;
}

// index may be len, everything from index on moves up one and the gap is returned
char *nili_vec_insert(const char *file, uint32_t line, uint32_t column, NiliVec *v, int64_t size, uint64_t index,
                      int64_t is_signed) {
    if (index > (uint64_t)v->len)
        nili_panic_index(file, line, column, index, (int)is_signed, (uint64_t)v->len);

    vec_reserve(file, line, column, v, size, 1);
    char *at = v->ptr + (int64_t)index * size;
    memmove(at + size, at, (size_t)((v->len - (int64_t)index) * size));
    v->len++;
    return at;
}

void nili_vec_remove(const char *file, uint32_t line, uint32_t column, NiliVec *v, int64_t size, uint64_t index,
                     int64_t is_signed, char *out) {
    if (index >= (uint64_t)v->len)
        nili_panic_index(file, line, column, index, (int)is_signed, (uint64_t)v->len);

    char *at = v->ptr + (int64_t)index * size;
    memcpy(out, at, (size_t)size);
    memmove(at, at + size, (size_t)((v->len - (int64_t)index - 1) * size));
    v->len--;
}

// a new vec holding a copy of count items, for Vec.from and clone
void nili_vec_copy(const char *file, uint32_t line, uint32_t column, NiliVec *out, const char *data, int64_t count,
                   int64_t size) {
    *out = (NiliVec){0};
    if (count == 0)
        return;

    vec_reserve(file, line, column, out, size, count);
    memcpy(out->ptr, data, (size_t)(count * size));
    out->len = count;
}

// Map is {entries, len, cap}. an entry is {int64 used, key, value} and size bytes long, the key always
// starts at byte 8. kind 0 keys are compared as key_size bytes, kind 1 (String) and 2 (str) by their text
typedef struct {
    char *entries;
    int64_t len;
    int64_t cap;
} NiliMap;

static uint64_t hash_bytes(const char *data, int64_t length) {
    uint64_t hash = 14695981039346656037u;
    for (int64_t i = 0; i < length; i++) {
        hash ^= (unsigned char)data[i];
        hash *= 1099511628211u;
    }
    return hash;
}

static const char *entry_key(const char *entry, int64_t kind, int64_t key_size, int64_t *length) {
    if (kind == 0) {
        *length = key_size;
        return entry + 8;
    }
    const char *text;
    memcpy(&text, entry + 8, sizeof(text));
    memcpy(length, entry + 8 + sizeof(text), sizeof(*length));
    return text;
}

static int64_t entry_used(const char *entry) {
    int64_t used;
    memcpy(&used, entry, sizeof(used));
    return used;
}

// the entry holding the key, or the empty one where it would go. cap is a power of two and never full
static char *map_probe(const NiliMap *m, int64_t size, int64_t kind, int64_t key_size, const char *data,
                       int64_t length, uint64_t hash) {
    uint64_t mask = (uint64_t)m->cap - 1;
    for (uint64_t i = hash & mask;; i = (i + 1) & mask) {
        char *entry = m->entries + (int64_t)i * size;
        if (!entry_used(entry))
            return entry;

        int64_t other_length;
        const char *other = entry_key(entry, kind, key_size, &other_length);
        if (other_length == length && memcmp(other, data, (size_t)length) == 0)
            return entry;
    }
}

static void map_grow(const char *file, uint32_t line, uint32_t column, NiliMap *m, int64_t size, int64_t kind,
                     int64_t key_size) {
    int64_t cap = m->cap == 0 ? 8 : m->cap * 2;
    if (cap > INT64_MAX / size)
        out_of_memory(file, line, column);
    NiliMap grown = {calloc((size_t)cap, (size_t)size), m->len, cap};
    if (!grown.entries)
        out_of_memory(file, line, column);

    for (int64_t i = 0; i < m->cap; i++) {
        const char *entry = m->entries + i * size;
        if (!entry_used(entry))
            continue;
        int64_t length;
        const char *key = entry_key(entry, kind, key_size, &length);
        memcpy(map_probe(&grown, size, kind, key_size, key, length, hash_bytes(key, length)), entry, (size_t)size);
    }

    free(m->entries);
    *m = grown;
}

// the entry for a key, made when it is not there yet. fresh says which, a fresh entry has no key or value
char *nili_map_slot(const char *file, uint32_t line, uint32_t column, NiliMap *m, int64_t size, int64_t kind,
                    int64_t key_size, const char *data, int64_t length, int64_t *fresh) {
    if ((m->len + 1) * 4 > m->cap * 3)
        map_grow(file, line, column, m, size, kind, key_size);

    char *entry = map_probe(m, size, kind, key_size, data, length, hash_bytes(data, length));
    *fresh = !entry_used(entry);
    if (*fresh) {
        int64_t used = 1;
        memcpy(entry, &used, sizeof(used));
        m->len++;
    }
    return entry;
}

char *nili_map_find(NiliMap *m, int64_t size, int64_t kind, int64_t key_size, const char *data, int64_t length) {
    if (m->cap == 0)
        return NULL;
    char *entry = map_probe(m, size, kind, key_size, data, length, hash_bytes(data, length));
    return entry_used(entry) ? entry : NULL;
}

// copies the entry to out and closes the gap by moving later entries of the same run back
int64_t nili_map_remove(NiliMap *m, int64_t size, int64_t kind, int64_t key_size, const char *data, int64_t length,
                        char *out) {
    char *entry = nili_map_find(m, size, kind, key_size, data, length);
    if (!entry)
        return 0;

    memcpy(out, entry, (size_t)size);
    uint64_t mask = (uint64_t)m->cap - 1;
    uint64_t hole = (uint64_t)((entry - m->entries) / size);
    for (uint64_t i = (hole + 1) & mask;; i = (i + 1) & mask) {
        char *next = m->entries + (int64_t)i * size;
        if (!entry_used(next))
            break;

        int64_t next_length;
        const char *key = entry_key(next, kind, key_size, &next_length);
        uint64_t home = hash_bytes(key, next_length) & mask;
        bool stays = hole <= i ? hole < home && home <= i : hole < home || home <= i;
        if (stays)
            continue;
        memcpy(m->entries + (int64_t)hole * size, next, (size_t)size);
        hole = i;
    }

    memset(m->entries + (int64_t)hole * size, 0, (size_t)size);
    m->len--;
    return 1;
}

// a vec of copies of the keys, String keys get their own text
void nili_map_keys(const char *file, uint32_t line, uint32_t column, NiliVec *out, NiliMap *m, int64_t size,
                   int64_t kind, int64_t key_size) {
    *out = (NiliVec){0};
    for (int64_t i = 0; i < m->cap; i++) {
        const char *entry = m->entries + i * size;
        if (!entry_used(entry))
            continue;

        char *slot = nili_vec_push(file, line, column, out, key_size);
        if (kind != 1) {
            memcpy(slot, entry + 8, (size_t)key_size);
            continue;
        }

        int64_t length;
        const char *text = entry_key(entry, kind, key_size, &length);
        NiliString copy = {0};
        if (length > 0) {
            reserve(file, line, column, &copy, length);
            memcpy(copy.ptr, text, (size_t)length);
            copy.len = length;
        }
        memcpy(slot, &copy, sizeof(copy));
    }
}
