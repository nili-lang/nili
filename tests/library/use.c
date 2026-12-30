#include "seal.h"
#include <stdio.h>
#include <string.h>

static int32_t square(int32_t x) { return x * x; }

int main(void) {
    char text[64] = {0};
    Seal old = {0}, young = {0};
    Tight tight;
    Either either;
    Point p = {3, 4};
    old.ages[2] = 30;
    young.ages[0] = 2;
    young.next = &old;
    tight.big = 40;
    either.whole = 2;
    int sum = (int)seal_add(2, 3);
    printf("%d %d %.1f %.1f\n", sum, (int)seal_calls(), seal_far(p), seal_move(p, 0.5f).x);
    printf("%d %d %d %d\n", seal_oldest(&young), (int)seal_tight(&tight, either), seal_each(5, square), seal_match(true, 'x'));
    int64_t n = seal_text(3, (uint8_t *)text, sizeof text);
    printf("%d %s\n", (int)n, text);
    return sizeof(Tight) == 5 ? 0 : 1;
}
