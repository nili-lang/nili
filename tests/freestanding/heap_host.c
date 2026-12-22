// gives the kernel from heap.nili a heap and a serial port, both from libc here
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void kheap(void);
int64_t heap_string(void);
int64_t heap_vec(void);
int64_t heap_map(void);
void heap_capacity(int32_t test);

// A freestanding host can supply an allocator with no available heap.
static int empty_heap;
static int reject_request;
static uint64_t expected_request;
void *__real_malloc(size_t);
void *__real_realloc(void *, size_t);

void *__wrap_malloc(size_t size) {
    if (!empty_heap)
        return __real_malloc(size);
    if (reject_request || (expected_request && size != expected_request))
        exit(8);
    return NULL;
}

void *__wrap_realloc(void *ptr, size_t size) {
    if (!empty_heap)
        return __real_realloc(ptr, size);
    if (reject_request || (expected_request && size != expected_request))
        exit(8);
    return NULL;
}

void host_putc(uint8_t c) {
    putchar(c);
}

int main(int argc, char **argv) {
    if (argc == 1) {
        kheap();
        return 0;
    }
    const char *test = argv[1];
    empty_heap = 1;
    if (!strcmp(test, "text-null")) {
        heap_string();
    } else if (!strcmp(test, "vec-null")) {
        heap_vec();
    } else if (!strcmp(test, "map-null")) {
        heap_map();
    } else {
        const char *cases[] = {"text-sum", "text-growth", "c-text", "vec-size", "vec-reserve", "map-size"};
        int32_t index = 0;
        while (index < 6 && strcmp(test, cases[index]))
            ++index;
        if (index == 6)
            return 2;
        reject_request = index != 1;
        expected_request = (UINT64_C(1) << 62) + 1;
        heap_capacity(index + 1);
    }
    return 7; // the configured panic hook must terminate instead
}
