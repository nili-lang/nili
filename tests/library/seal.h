// made by nili build --lib, for libseal
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Point Point;
struct Point {
    double x;
    double y;
};

typedef struct Seal Seal;
struct Seal {
    uint8_t *name;
    Point at;
    int32_t ages[3];
    Seal *next;
};

typedef struct Tight Tight;
struct __attribute__((packed)) Tight {
    uint8_t small;
    uint32_t big;
};

typedef union Either Either;
union Either {
    uint32_t whole;
    float half;
};

// adds two numbers,
// and counts how often
int64_t seal_add(int64_t a, int64_t b);
int64_t seal_calls(void);
double seal_far(Point p);
Point seal_move(Point p, float by);
int32_t seal_oldest(Seal *s);
uint32_t seal_tight(Tight *t, Either e);
// how many bytes it wrote into out. the text is made on several threads
int64_t seal_text(int64_t n, uint8_t *out, int64_t room);
int32_t seal_each(int32_t n, int32_t (*f)(int32_t));
int64_t seal_divide(int64_t a, int64_t b);
// an extern func in a module of the library's own is there for others too
bool seal_match(bool a, uint32_t b);

#ifdef __cplusplus
}
#endif
