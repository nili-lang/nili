#include <stdlib.h>
#include <string.h>
#include "odd.h"
int counter = 3;
const char *const version = "1.2";
const color sky = { 1, 2, 3, 4 };
int match(struct match *m) { return m->next ? m->in + match(m->next) : m->in; }
int add(int a, int b) { return a + b; }
color mix(color a, color b) { color c = { (a.r + b.r) / 2, (a.g + b.g) / 2, (a.b + b.b) / 2, 255 }; return c; }
vec scale(vec v, float by) { v.x *= by; v.y *= by; return v; }
mixed grow(mixed m, int by) { m.whole += by; m.inner[1].y += by; m.grid[1][2] += by; m.shape = SQUARE_ONE; m.n = strlen(m.name); m.on = !m.on; return m; }
bits next_bits(bits b) { b.small--; b.rest++; b.flag = !b.flag; b.how = SLOWER; b.after++; b.far *= 3; return b; }
tight tighten(tight t) { t.b = -t.b; t.c++; return t; }
two pair(two t) { t.b *= 2; t.c++; return t; }
lined line_up(lined l) { l.m[3] += 1; l.n++; return l; }
int visit_all(visit f, void *data) { return f("one", data) + f("two", data); }
int vsum(int count, va_list l) { int s = 0; while (count--) s += va_arg(l, int); return s; }
int sum(int count, ...) { va_list l; va_start(l, count); int s = vsum(count, l); va_end(l); return s; }
struct opaque { int n; };
opaque *opaque_new(int n) { opaque *o = malloc(sizeof *o); o->n = n; return o; }
int opaque_get(const opaque *o) { return o->n; }
void opaque_free(opaque *o) { free(o); }
handle *handle_new(void) { return malloc(1); }
void handle_free(handle *h) { free(h); }
int print(int min, char c, signed char sc) { return min + c + sc; }
long as_long(unsigned long x) { return (long)x + 1; }
int old_style() { return 9; }
long double no_way(long double x) { return x; }
wide_one no_way_too(wide_one w) { return w; }
void in_arrays(int a[4], int grid[][3]) { a[3] = grid[1][2]; }
static int longest(const char *name, void *data) { return (int)strlen(name) + (data != 0); }
visit pick(int which) { return which ? longest : 0; }
int use_plain(plain_func *f, int x) { return f(x) + 1; }
int is_open_end(open_end *o) { return o->items[0] + o->items[o->n - 1]; }
int renamed(int x) { return x + 100; }
size_t odd_size(int which) {
    switch (which) {
    case 0: return sizeof(mixed); case 1: return offsetof(mixed, inner); case 2: return offsetof(mixed, grid);
    case 3: return sizeof(bits); case 4: return offsetof(bits, after); case 5: return sizeof(tight);
    case 6: return sizeof(tight_union); case 7: return offsetof(tight_union, end); case 8: return sizeof(two);
    case 9: return offsetof(two, c); case 10: return sizeof(lined); case 11: return _Alignof(lined);
    case 12: return sizeof(far_lined); case 13: return sizeof(open_end); case 14: return sizeof(wide_one);
    case 15: return offsetof(wide_one, n); case 16: return sizeof(part); case 17: return offsetof(mixed, on);
    }
    return 0;
}
