// the soft float helpers a kernel gets from its compiler runtime. with +soft-float a double travels as its bits
// in an integer register, so these take and give uint64_t and let the host's own floats do the work
#include <stdint.h>
#include <string.h>

static double d(uint64_t bits) {
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static uint64_t b(double value) {
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

uint64_t __adddf3(uint64_t x, uint64_t y) { return b(d(x) + d(y)); }
uint64_t __subdf3(uint64_t x, uint64_t y) { return b(d(x) - d(y)); }
uint64_t __muldf3(uint64_t x, uint64_t y) { return b(d(x) * d(y)); }
uint64_t __divdf3(uint64_t x, uint64_t y) { return b(d(x) / d(y)); }
uint64_t __negdf2(uint64_t x) { return x ^ 0x8000000000000000u; }
int __unorddf2(uint64_t x, uint64_t y) { return d(x) != d(x) || d(y) != d(y); }
// the compares give 0 for equal, below 0 for less and above 0 for more, and unordered goes the false way
int __eqdf2(uint64_t x, uint64_t y) { return __unorddf2(x, y) ? 1 : d(x) < d(y) ? -1 : d(x) > d(y); }
int __nedf2(uint64_t x, uint64_t y) { return __eqdf2(x, y); }
int __ltdf2(uint64_t x, uint64_t y) { return __eqdf2(x, y); }
int __ledf2(uint64_t x, uint64_t y) { return __eqdf2(x, y); }
int __gtdf2(uint64_t x, uint64_t y) { return __unorddf2(x, y) ? -1 : d(x) < d(y) ? -1 : d(x) > d(y); }
int __gedf2(uint64_t x, uint64_t y) { return __gtdf2(x, y); }
uint64_t __floatdidf(int64_t x) { return b((double)x); }
uint64_t __floatundidf(uint64_t x) { return b((double)x); }
uint64_t __floatsidf(int32_t x) { return b((double)x); }
uint64_t __floatunsidf(uint32_t x) { return b((double)x); }
int64_t __fixdfdi(uint64_t x) { return (int64_t)d(x); }
uint64_t __fixunsdfdi(uint64_t x) { return (uint64_t)d(x); }
int32_t __fixdfsi(uint64_t x) { return (int32_t)d(x); }
uint32_t __fixunsdfsi(uint64_t x) { return (uint32_t)d(x); }
