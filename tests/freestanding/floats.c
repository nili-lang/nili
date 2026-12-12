// compares the runtime core's float text with the hosted runtime's, which uses printf and strtod
#include "../../runtime/runtime.c"

#include <math.h>

int64_t core_format(const double *value, char *out);
int64_t core_parse(const char *text, double *out);

static uint64_t state = 88172645463325252u;
static int failures;

static uint64_t next(void) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

static double from_bits(uint64_t bits) {
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static void check_format(double value) {
    char want[64] = {0};
    char got[64] = {0};
    int64_t want_length = nili_format_float(want, value);
    int64_t got_length = core_format(&value, got);
    if (want_length != got_length || memcmp(want, got, (size_t)want_length) != 0) {
        if (failures++ < 10)
            printf("format %a: want %s got %.*s\n", value, want, (int)got_length, got);
    }
}

static void check_parse(const char *text) {
    NiliOptionFloat want;
    nili_parse_float("", 0, 0, &want, text, (int64_t)strlen(text));
    double got = 0;
    int64_t got_tag = core_parse(text, &got);
    bool same = want.tag == got_tag &&
                (!got_tag || (isnan(got) ? isnan(want.value) : memcmp(&got, &want.value, sizeof(got)) == 0));
    if (!same && failures++ < 10)
        printf("parse '%.80s': want %d %a got %d %a\n", text, (int)want.tag, want.value, (int)got_tag, got);
}

static void check_value(double value) {
    char text[1200];
    check_format(value);
    const char *formats[] = {"%.17g", "%.16g", "%.15g", "%.3g", "%a", "%A", "%.25e", "%.1e"};
    for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); i++) {
        snprintf(text, sizeof(text), formats[i], value);
        check_parse(text);
    }
    // the exact middle between value and the next float up, and just around it
    if (isfinite(value) && value >= 0) {
        long double middle = ((long double)value + (long double)nextafter(value, INFINITY)) / 2;
        snprintf(text, sizeof(text), "%.900Lg", middle);
        check_parse(text);
        size_t length = strlen(text);
        if (length < sizeof(text) - 2 && strchr(text, '.') && !strchr(text, 'e')) {
            text[length] = '1';
            text[length + 1] = '\0';
            check_parse(text);
            text[length] = '\0';
            text[length - 1] = (char)(text[length - 1] == '0' ? '0' : text[length - 1] - 1);
            check_parse(text);
        }
    }
}

int main(void) {
    const char *texts[] = {
        "", " 1", "\t1", "\n1", "\r1", "\v 1", "\f-2", "1 ", "+", "-", ".", "+.", "e1", "1e", "1e+", "1e-x", "1.e5",
        ".5", "5.", "-.5e-1", "0x", "0X", "0x.", "0x.p1", "0x1p", "0x1p+", "0x1.8p1", "0x.8p1", "-0x1P-1074",
        "0x1p-1075", "0x1p-1076", "0x3p-1076", "0x1.fffffffffffffp1023", "0x1.fffffffffffff8p1023", "0x1p1024",
        "inf", "-INF", "Infinity", "infinit", "infinityx", "nan", "-NaN", "nan()", "nan(abc_12)", "nan(a b)",
        "nan(", "nanx", "1e400", "-1e400", "1e-400", "4.9e-324", "2.4703282292062327e-324",
        "2.4703282292062328e-324", "2.2250738585072011e-308", "2.2250738585072014e-308",
        "1.7976931348623157e308", "1.7976931348623158e308", "1.7976931348623159e308", "0", "-0", "0.0e999999",
        "00000000000000000000000001.5", "9007199254740993", "9007199254740993.0000000000000000000001",
        "1e99999999999999999999", "1e-99999999999999999999", "0.000000000000000000000000000000000000001e40",
        "123456789012345678901234567890", "1_000", "1,5", "١", "0x1g", "1e5x", "--1", "+-1", "1.5.5",
    };
    for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++)
        check_parse(texts[i]);

    // more than the core keeps exactly, the rest only counts as being there
    char long_text[2100];
    memset(long_text, '9', 2000);
    long_text[2000] = '\0';
    check_parse(long_text);
    memcpy(long_text, "0.", 2);
    check_parse(long_text);
    memset(long_text, '0', 2000);
    long_text[0] = '1';
    long_text[1] = '.';
    long_text[1999] = '1';
    check_parse(long_text);

    double specials[] = {0.0, -0.0, INFINITY, -INFINITY, NAN, 0.1, 0.5, 1.0, 1e15, 1e16, 1e17, 1e21, 1e22, 1e23,
                         123456789.0, 0.0001, 0.00001, 5e-324, -5e-324, 2.2250738585072014e-308, 1.7976931348623157e308,
                         9007199254740992.0, 9007199254740993.0, 1.0 / 3.0, 2.0 / 3.0, 100.0, 1e100, 1e-100};
    for (size_t i = 0; i < sizeof(specials) / sizeof(specials[0]); i++)
        check_value(specials[i]);

    for (int i = 0; i < 4000; i++)
        check_value(from_bits(next()));
    // numbers people write, with few digits and all kinds of exponents
    for (int i = 0; i < 4000; i++) {
        char text[64];
        snprintf(text, sizeof(text), "%llue%d", (unsigned long long)(next() % 100000000000000000u),
                 (int)(next() % 700) - 350);
        check_parse(text);
        double value;
        if (core_parse(text, &value))
            check_value(value);
    }
    // subnormals
    for (int i = 0; i < 1000; i++)
        check_value(from_bits(next() & 0x000fffffffffffffu));

    if (failures == 0)
        printf("floats match\n");
    return failures != 0;
}
