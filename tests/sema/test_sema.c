#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <nili/parser.h>
#include <nili/sema.h>

static bool check_source(const char *source, Sema *sema) {
    Lexer lexer;
    lexer_init(&lexer, source);

    Parser parser;
    parser_init(&parser, &lexer);

    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    bool ok = sema_check(sema, program);
    assert(ok == !sema->had_error);

    ast_program_free(program);
    return ok;
}

static void expect_ok(const char *source) {
    Sema sema;
    if (!check_source(source, &sema)) {
        fprintf(stderr, "unexpected error: %s\n", sema.error_message);
        assert(0);
    }
}

static void expect_error(const char *source, const char *message) {
    Sema sema;
    assert(!check_source(source, &sema));
    if (strcmp(sema.error_message, message) != 0) {
        fprintf(stderr, "expected '%s', got '%s'\n", message, sema.error_message);
        assert(0);
    }
}

static void test_valid_programs(void) {
    expect_ok("name = \"Tuna\"; mut age = 18; age = 19; func main() { print(name); }");
    expect_ok("func main() { greet(); } func greet() { }");
    expect_ok("ikwid func print(msg: str) { }");
    expect_ok("func add(a: int, b: int) -> int { return a + b; }");
    expect_ok("x = 1; func f() { mut x = 2; x = 3; }");
    expect_ok("mut count = 0; func inc() { count = count + 1; }");
}

static void test_name_errors(void) {
    expect_error("print(y);", "undefined name 'y'");
    expect_error("x = x;", "undefined name 'x'");
    expect_error("func f() { return z; }", "undefined name 'z'");
    expect_error("func f() { { a = 1; } print(a); }", "undefined name 'a'");
}

static void test_declaration_errors(void) {
    expect_error("x = 1; x = 2;", "cannot assign to immutable 'x'");
    expect_error("func f(a: int) { a = 1; }", "cannot assign to immutable 'a'");
    expect_error("f = 1; func f() { }", "cannot assign to function 'f'");
    expect_error("mut x = 1; mut x = 2;", "'x' is already declared");
    expect_error("func f() { } func f() { }", "'f' is already declared");
    expect_error("func f(a: int, a: int) { }", "'a' is already declared");
    expect_error("func f() { func g() { } }", "functions can only be declared at top level");
}

static void test_ikwid(void) {
    expect_error("func print() { }", "'print' is a builtin, use ikwid func to override");
    expect_error("ikwid func foo() { }", "ikwid func 'foo' overrides nothing");
}

static void test_error_position(void) {
    Sema sema;
    assert(!check_source("a = 1;\nprint(b);", &sema));
    assert(sema.error_line == 2);
    assert(sema.error_column == 7);
}

int main(void) {
    test_valid_programs();
    test_name_errors();
    test_declaration_errors();
    test_ikwid();
    test_error_position();

    printf("sema tests passed\n");
    return 0;
}
