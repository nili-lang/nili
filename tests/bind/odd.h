/* everything that is odd in c headers */
#ifndef ODD_H
#define ODD_H
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "part.h"

#define WIDTH 800
#define LOW -5
#define MASK 0xffff0000u
#define BIG_ONE 18446744073709551615ull
#define RATIO 0.1
#define SMALL 1.5f
#define LETTER 'n'
#define TITLE "a \"seal\"\tand\n more \\ \xc3\xa7"
#define EMPTY_TEXT ""
#define ODD_API __attribute__((visibility("default")))
#define SQUARE(x) ((x) * (x))
#define HERE __LINE__
#define ODD_WORD unsigned short
#define ODD_OPEN {
#define TWICE_WIDTH (WIDTH * 2)

typedef struct { uint8_t r, g, b, a; } color;
#define RED_ONE ((color){ 230, 41, 55, 255 })

typedef struct vec { float x, y; } vec;
typedef vec size;

typedef enum { FAST, SLOW = 10, SLOWER } speed;
enum mood { SAD = -1, HAPPY = 1 };
enum { LOOSE = 42 };
typedef enum { TOP_BIT = 0x80000000u } wide_flag;

typedef struct opaque opaque;
typedef void handle;

typedef int (*visit)(const char *name, void *data);
typedef int plain_func(int);

/* a tag, a field and a function with the same name, and words of nili */
struct match { int in; int func; struct match *next; };
int match(struct match *match);

typedef struct mixed {
    char name[12];
    union { int whole; float part; struct { short low, high; } halves; };
    enum { ROUND, SQUARE_ONE } shape;
    struct { double x; long y; } inner[2];
    visit call;
    int (*table[2])(int);
    const char *const *words;
    int grid[2][3];
    size_t n;
    bool on;
} mixed;

typedef struct bits {
    int small : 3;
    unsigned rest : 13;
    bool flag : 1;
    speed how : 4;
    char after;
    uint64_t far : 40;
} bits;

typedef struct __attribute__((packed)) { char a; long long b; short c; } tight;
typedef struct __attribute__((packed)) { union __attribute__((packed)) { uint32_t id; struct __attribute__((packed)) { char k; short v; char z; char w; } at; } u; char end; } tight_union;
#pragma pack(push, 2)
typedef struct { char a; int b; char c; } two;
#pragma pack(pop)
typedef struct { _Alignas(16) float m[4]; int n; } lined;
typedef struct { _Alignas(64) char room[64]; } far_lined;
typedef struct { int n; int items[]; } open_end;
typedef struct { long double wide; int n; } wide_one;

extern int counter;
extern const char *const version;
extern const color sky;

ODD_API int add(int a, int b);
color mix(color a, color b);
vec scale(vec v, float by);
mixed grow(mixed m, int by);
bits next_bits(bits b);
tight tighten(tight t);
two pair(two t);
lined line_up(lined l);
int visit_all(visit f, void *data);
int sum(int count, ...);
int vsum(int count, va_list list);
opaque *opaque_new(int n);
int opaque_get(const opaque *o);
void opaque_free(opaque *o);
handle *handle_new(void);
void handle_free(handle *);
int print(int min, char c, signed char sc);
long as_long(unsigned long x);
int old_style();
long double no_way(long double x);
wide_one no_way_too(wide_one w);
void in_arrays(int a[4], int grid[][3]);
visit pick(int which);
int use_plain(plain_func *f, int x);
size_t odd_size(int which);
extern int is_open_end(open_end *o);

#define GLUE2(a, b) #a b
#define GLUE(a, b) GLUE2(a, b)
int renamed(int x) __asm__(GLUE(__USER_LABEL_PREFIX__, "real_name"));
#define add_alias add
#define LAST_ONE ((visit)-1)

static inline int twice(int x) { return x * 2; }
static inline vec flip(vec v) { vec out = { v.y, v.x }; return out; }
static inline int call_it(int (*f)(int), int x) { return f(x); }
static const double odd_pi = 3.25;
static const int odd_list[3] = { 1, 2, 3 };
#endif
