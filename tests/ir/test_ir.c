#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <nili/ir.h>
#include <nili/parser.h>
#include <nili/sema.h>

static void expect_ir(const char *source, const char *expected) {
    Lexer lexer;
    lexer_init(&lexer, source);

    Parser parser;
    parser_init(&parser, &lexer);

    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    Sema sema;
    assert(sema_check(&sema, program));

    IrModule *module = ir_lower(program);
    assert(module != NULL);

    FILE *out = tmpfile();
    assert(out != NULL);
    ir_module_print(out, module);

    char buffer[4096];
    rewind(out);
    size_t read = fread(buffer, 1, sizeof(buffer) - 1, out);
    buffer[read] = '\0';
    fclose(out);

    if (strcmp(buffer, expected) != 0) {
        fprintf(stderr, "expected:\n%s\ngot:\n%s\n", expected, buffer);
        assert(0);
    }

    ir_module_free(module);
    ast_program_free(program);
}

static void test_return_constant(void) {
    expect_ir(
        "func main() -> int { return 0; }",
        "func main() -> int\n"
        "bb0:\n"
        "  ret 0\n"
    );
}

static void test_globals_and_init(void) {
    expect_ir(
        "name = \"Tuna\";\n"
        "mut age = 18;\n"
        "age = age + 1;\n"
        "func main() { print(name); }\n",
        "global @name: str\n"
        "global @age: int\n"
        "\n"
        "func main()\n"
        "bb0:\n"
        "  %0: str = load @name\n"
        "  call builtin print(%0)\n"
        "  ret\n"
        "\n"
        "func .init()\n"
        "bb0:\n"
        "  store @name, \"Tuna\"\n"
        "  store @age, 18\n"
        "  %0: int = load @age\n"
        "  %1: int = add %0, 1\n"
        "  store @age, %1\n"
        "  ret\n"
    );
}

static void test_params_and_operators(void) {
    expect_ir(
        "func f(a: int, b: float) -> bool {\n"
        "    u: uint = 7 % 2;\n"
        "    c = -b * 2.5;\n"
        "    return a >= 3;\n"
        "}\n",
        "func f(int, float) -> bool\n"
        "  slot a: int\n"
        "  slot b: float\n"
        "  slot u: uint\n"
        "  slot c: float\n"
        "bb0:\n"
        "  store a, arg0\n"
        "  store b, arg1\n"
        "  %0: uint = rem 7, 2\n"
        "  store u, %0\n"
        "  %1: float = load b\n"
        "  %2: float = neg %1\n"
        "  %3: float = mul %2, 2.5\n"
        "  store c, %3\n"
        "  %4: int = load a\n"
        "  %5: bool = ge %4, 3\n"
        "  ret %5\n"
    );
}

static void test_if_without_else(void) {
    expect_ir(
        "func main() -> int {\n"
        "    mut x = 1;\n"
        "    if x < 2 { x = 3; }\n"
        "    return x;\n"
        "}\n",
        "func main() -> int\n"
        "  slot x: int\n"
        "bb0:\n"
        "  store x, 1\n"
        "  %0: int = load x\n"
        "  %1: bool = lt %0, 2\n"
        "  br %1, bb1, bb2\n"
        "bb1:\n"
        "  store x, 3\n"
        "  jmp bb2\n"
        "bb2:\n"
        "  %2: int = load x\n"
        "  ret %2\n"
    );
}

static void test_if_else_both_return(void) {
    expect_ir(
        "func magnitude(x: int) -> int {\n"
        "    if x < 0 { return -x; } else { return x; }\n"
        "}\n",
        "func magnitude(int) -> int\n"
        "  slot x: int\n"
        "bb0:\n"
        "  store x, arg0\n"
        "  %0: int = load x\n"
        "  %1: bool = lt %0, 0\n"
        "  br %1, bb1, bb2\n"
        "bb1:\n"
        "  %2: int = load x\n"
        "  %3: int = neg %2\n"
        "  ret %3\n"
        "bb2:\n"
        "  %4: int = load x\n"
        "  ret %4\n"
        "bb3:\n"
        "  unreachable\n"
    );
}

static void test_shadowing(void) {
    expect_ir(
        "x = 1;\n"
        "func f() {\n"
        "    mut x = x + 1;\n"
        "    { mut x = 5; x = 6; }\n"
        "    x = 7;\n"
        "}\n",
        "global @x: int\n"
        "\n"
        "func f()\n"
        "  slot x: int\n"
        "  slot x.1: int\n"
        "bb0:\n"
        "  %0: int = load @x\n"
        "  %1: int = add %0, 1\n"
        "  store x, %1\n"
        "  store x.1, 5\n"
        "  store x.1, 6\n"
        "  store x, 7\n"
        "  ret\n"
        "\n"
        "func .init()\n"
        "bb0:\n"
        "  store @x, 1\n"
        "  ret\n"
    );
}

static void test_calls(void) {
    expect_ir(
        "ikwid func print(msg: str) { }\n"
        "func twice(n: int) -> int { return n * 2; }\n"
        "func main() { print(\"hi\\n\"); y = twice(twice(1)); }\n",
        "func print(str)\n"
        "  slot msg: str\n"
        "bb0:\n"
        "  store msg, arg0\n"
        "  ret\n"
        "\n"
        "func twice(int) -> int\n"
        "  slot n: int\n"
        "bb0:\n"
        "  store n, arg0\n"
        "  %0: int = load n\n"
        "  %1: int = mul %0, 2\n"
        "  ret %1\n"
        "\n"
        "func main()\n"
        "  slot y: int\n"
        "bb0:\n"
        "  call @print(\"hi\\n\")\n"
        "  %0: int = call @twice(1)\n"
        "  %1: int = call @twice(%0)\n"
        "  store y, %1\n"
        "  ret\n"
    );
}

static void test_code_after_return(void) {
    expect_ir(
        "func f() { return; print(1); }",
        "func f()\n"
        "bb0:\n"
        "  ret\n"
        "bb1:\n"
        "  call builtin print(1)\n"
        "  ret\n"
    );
}

static void test_top_level_if(void) {
    expect_ir(
        "mut n = 1;\n"
        "if n == 1 { n = 2; }\n"
        "m = n;\n",
        "global @n: int\n"
        "global @m: int\n"
        "\n"
        "func .init()\n"
        "bb0:\n"
        "  store @n, 1\n"
        "  %0: int = load @n\n"
        "  %1: bool = eq %0, 1\n"
        "  br %1, bb1, bb2\n"
        "bb1:\n"
        "  store @n, 2\n"
        "  jmp bb2\n"
        "bb2:\n"
        "  %2: int = load @n\n"
        "  store @m, %2\n"
        "  ret\n"
    );
}

static void test_while_loop(void) {
    expect_ir(
        "func f() {\n"
        "    mut i = 0;\n"
        "    while i < 10 {\n"
        "        i = i + 1;\n"
        "        if i == 2 { continue; }\n"
        "        if i == 5 { break; }\n"
        "    }\n"
        "}\n",
        "func f()\n"
        "  slot i: int\n"
        "bb0:\n"
        "  store i, 0\n"
        "  jmp bb1\n"
        "bb1:\n"
        "  %0: int = load i\n"
        "  %1: bool = lt %0, 10\n"
        "  br %1, bb2, bb3\n"
        "bb2:\n"
        "  %2: int = load i\n"
        "  %3: int = add %2, 1\n"
        "  store i, %3\n"
        "  %4: int = load i\n"
        "  %5: bool = eq %4, 2\n"
        "  br %5, bb4, bb5\n"
        "bb3:\n"
        "  ret\n"
        "bb4:\n"
        "  jmp bb1\n"
        "bb5:\n"
        "  %6: int = load i\n"
        "  %7: bool = eq %6, 5\n"
        "  br %7, bb6, bb7\n"
        "bb6:\n"
        "  jmp bb3\n"
        "bb7:\n"
        "  jmp bb1\n"
    );
}

static void test_short_circuit(void) {
    expect_ir(
        "func f(a: bool, b: bool) -> bool { return !a && b; }",
        "func f(bool, bool) -> bool\n"
        "  slot a: bool\n"
        "  slot b: bool\n"
        "  slot .tmp: bool\n"
        "bb0:\n"
        "  store a, arg0\n"
        "  store b, arg1\n"
        "  %0: bool = load a\n"
        "  %1: bool = not %0\n"
        "  store .tmp, %1\n"
        "  br %1, bb1, bb2\n"
        "bb1:\n"
        "  %2: bool = load b\n"
        "  store .tmp, %2\n"
        "  jmp bb2\n"
        "bb2:\n"
        "  %3: bool = load .tmp\n"
        "  ret %3\n"
    );

    expect_ir(
        "x = true || false;",
        "global @x: bool\n"
        "\n"
        "func .init()\n"
        "  slot .tmp: bool\n"
        "bb0:\n"
        "  store .tmp, true\n"
        "  br true, bb2, bb1\n"
        "bb1:\n"
        "  store .tmp, false\n"
        "  jmp bb2\n"
        "bb2:\n"
        "  %0: bool = load .tmp\n"
        "  store @x, %0\n"
        "  ret\n"
    );
}

static void test_compound_assign(void) {
    expect_ir(
        "func f() { mut u: uint = 10; u -= 3; }",
        "func f()\n"
        "  slot u: uint\n"
        "bb0:\n"
        "  store u, 10\n"
        "  %0: uint = load u\n"
        "  %1: uint = sub %0, 3\n"
        "  store u, %1\n"
        "  ret\n"
    );
}

static void test_char_values(void) {
    expect_ir(
        "c = 'a';\nd = '\\n';\ne = '€';\n",
        "global @c: char\n"
        "global @d: char\n"
        "global @e: char\n"
        "\n"
        "func .init()\n"
        "bb0:\n"
        "  store @c, 97\n"
        "  store @d, 10\n"
        "  store @e, 8364\n"
        "  ret\n"
    );
}

static void test_conversions(void) {
    expect_ir(
        "func f(n: int) -> float { same = int(n); return float(same); }",
        "func f(int) -> float\n"
        "  slot n: int\n"
        "  slot same: int\n"
        "bb0:\n"
        "  store n, arg0\n"
        "  %0: int = load n\n"
        "  store same, %0\n"
        "  %1: int = load same\n"
        "  %2: float = convert %1\n"
        "  ret %2\n"
    );
}

static void test_negative_literals(void) {
    expect_ir(
        "func f() { a = -9223372036854775808; b = -0x10; c = -2.5; d = -(1 + 2); }",
        "func f()\n"
        "  slot a: int\n"
        "  slot b: int\n"
        "  slot c: float\n"
        "  slot d: int\n"
        "bb0:\n"
        "  store a, -9223372036854775808\n"
        "  store b, -16\n"
        "  %0: float = neg 2.5\n"
        "  store c, %0\n"
        "  %1: int = add 1, 2\n"
        "  %2: int = neg %1\n"
        "  store d, %2\n"
        "  ret\n"
    );
}

static void test_for_loops(void) {
    expect_ir(
        "func f() { for i in 0..3 { continue; } }",
        "func f()\n"
        "  slot .tmp: int\n"
        "  slot i: int\n"
        "bb0:\n"
        "  store .tmp, 3\n"
        "  store i, 0\n"
        "  jmp bb1\n"
        "bb1:\n"
        "  %0: int = load i\n"
        "  %1: int = load .tmp\n"
        "  %2: bool = lt %0, %1\n"
        "  br %2, bb2, bb4\n"
        "bb2:\n"
        "  jmp bb3\n"
        "bb3:\n"
        "  %3: int = load i\n"
        "  %4: int = add %3, 1\n"
        "  store i, %4\n"
        "  jmp bb1\n"
        "bb4:\n"
        "  ret\n"
    );

    expect_ir(
        "func f() { for j in 1..=2 { } }",
        "func f()\n"
        "  slot .tmp: int\n"
        "  slot j: int\n"
        "bb0:\n"
        "  store .tmp, 2\n"
        "  store j, 1\n"
        "  jmp bb1\n"
        "bb1:\n"
        "  %0: int = load j\n"
        "  %1: int = load .tmp\n"
        "  %2: bool = le %0, %1\n"
        "  br %2, bb2, bb5\n"
        "bb2:\n"
        "  jmp bb3\n"
        "bb3:\n"
        "  %3: int = load j\n"
        "  %4: int = load .tmp\n"
        "  %5: bool = eq %3, %4\n"
        "  br %5, bb5, bb4\n"
        "bb4:\n"
        "  %6: int = load j\n"
        "  %7: int = add %6, 1\n"
        "  store j, %7\n"
        "  jmp bb1\n"
        "bb5:\n"
        "  ret\n"
    );
}

static void test_panic_call(void) {
    expect_ir(
        "func f(n: int) -> int { if n < 0 { panic(\"neg\"); } return n; }",
        "func f(int) -> int\n"
        "  slot n: int\n"
        "bb0:\n"
        "  store n, arg0\n"
        "  %0: int = load n\n"
        "  %1: bool = lt %0, 0\n"
        "  br %1, bb1, bb2\n"
        "bb1:\n"
        "  call builtin panic(\"neg\")\n"
        "  unreachable\n"
        "bb2:\n"
        "  %2: int = load n\n"
        "  ret %2\n"
    );
}

static void test_arrays(void) {
    expect_ir(
        "func f(i: int) -> int { mut a = [1, 2]; a[i] += 3; return a[0] + len([0; 4]); }",
        "func f(int) -> int\n"
        "  slot i: int\n"
        "  slot a: [int; 2]\n"
        "bb0:\n"
        "  store i, arg0\n"
        "  %0: [int; 2] = array 1, 2\n"
        "  store a, %0\n"
        "  %1: *[int; 2] = addr a\n"
        "  %2: int = load i\n"
        "  %3: *int = index %1, %2\n"
        "  %4: int = read %3\n"
        "  %5: int = add %4, 3\n"
        "  write %3, %5\n"
        "  %6: *[int; 2] = addr a\n"
        "  %7: *int = index %6, 0\n"
        "  %8: int = read %7\n"
        "  %9: [int; 4] = fill 0\n"
        "  %10: int = add %8, 4\n"
        "  ret %10\n"
    );
}

static void test_slices(void) {
    expect_ir(
        "func f(xs: []int) -> int { s = xs[1..]; return len(s) + s[0]; }",
        "func f([]int) -> int\n"
        "  slot xs: []int\n"
        "  slot s: []int\n"
        "bb0:\n"
        "  store xs, arg0\n"
        "  %0: []int = load xs\n"
        "  %1: int = len %0\n"
        "  %2: []int = slice %0, 1, %1\n"
        "  store s, %2\n"
        "  %3: []int = load s\n"
        "  %4: int = len %3\n"
        "  %5: []int = load s\n"
        "  %6: *int = index %5, 0\n"
        "  %7: int = read %6\n"
        "  %8: int = add %4, %7\n"
        "  ret %8\n"
    );
}

static void test_structs(void) {
    expect_ir(
        "struct P { x: int, y: int } func f(a: int) -> int { mut p = P { y: a, x: 2 }; p.y += 1; return p.x; }",
        "func f(int) -> int\n"
        "  slot a: int\n"
        "  slot p: P\n"
        "bb0:\n"
        "  store a, arg0\n"
        "  %0: int = load a\n"
        "  %1: P = struct 2, %0\n"
        "  store p, %1\n"
        "  %2: *P = addr p\n"
        "  %3: *int = field %2, 1\n"
        "  %4: int = read %3\n"
        "  %5: int = add %4, 1\n"
        "  write %3, %5\n"
        "  %6: *P = addr p\n"
        "  %7: *int = field %6, 0\n"
        "  %8: int = read %7\n"
        "  ret %8\n"
    );
}

static void test_methods(void) {
    expect_ir(
        "struct C { n: int } impl C { func bump(mut self) { self.n += 1; } func get(self) -> int { return self.n; } }\n"
        "func f() -> int { mut c = C { n: 1 }; c.bump(); return c.get(); }",
        "func C.bump(*C)\n"
        "  slot self: *C\n"
        "bb0:\n"
        "  store self, arg0\n"
        "  %0: *C = load self\n"
        "  %1: *int = field %0, 0\n"
        "  %2: int = read %1\n"
        "  %3: int = add %2, 1\n"
        "  write %1, %3\n"
        "  ret\n"
        "\n"
        "func C.get(C) -> int\n"
        "  slot self: C\n"
        "bb0:\n"
        "  store self, arg0\n"
        "  %0: *C = addr self\n"
        "  %1: *int = field %0, 0\n"
        "  %2: int = read %1\n"
        "  ret %2\n"
        "\n"
        "func f() -> int\n"
        "  slot c: C\n"
        "bb0:\n"
        "  %0: C = struct 1\n"
        "  store c, %0\n"
        "  %1: *C = addr c\n"
        "  call @C.bump(%1)\n"
        "  %2: C = load c\n"
        "  %3: int = call @C.get(%2)\n"
        "  ret %3\n"
    );
}

static void test_match(void) {
    expect_ir(
        "enum E { A, B(int) } func f(e: E) -> int { match e { E.B(n) => { return n; } E.A => { } } return 0; }\n"
        "func g() -> E { return E.B(5); }",
        "func f(E) -> int\n"
        "  slot e: E\n"
        "  slot .tmp: E\n"
        "  slot n: int\n"
        "bb0:\n"
        "  store e, arg0\n"
        "  %0: E = load e\n"
        "  store .tmp, %0\n"
        "  %1: *E = addr .tmp\n"
        "  %2: *int = field %1, 0\n"
        "  %3: int = read %2\n"
        "  %4: bool = eq %3, 1\n"
        "  br %4, bb2, bb4\n"
        "bb1:\n"
        "  ret 0\n"
        "bb2:\n"
        "  %5: *E = addr .tmp\n"
        "  %6: *int = field %5, 1\n"
        "  %7: int = read %6\n"
        "  store n, %7\n"
        "  %8: int = load n\n"
        "  ret %8\n"
        "bb3:\n"
        "  jmp bb1\n"
        "bb4:\n"
        "  jmp bb3\n"
        "\n"
        "func g() -> E\n"
        "bb0:\n"
        "  %0: E = struct 1, 5\n"
        "  ret %0\n"
    );
}

static void test_drops(void) {
    expect_ir(
        "func f() { b = box(1); c = b; }",
        "func f()\n"
        "  slot b: Box[int]\n"
        "  slot .tmp: bool\n"
        "  slot c: Box[int]\n"
        "  slot .tmp.1: bool\n"
        "bb0:\n"
        "  %0: Box[int] = box 1\n"
        "  store b, %0\n"
        "  store .tmp, true\n"
        "  %1: Box[int] = load b\n"
        "  store .tmp, false\n"
        "  store c, %1\n"
        "  store .tmp.1, true\n"
        "  %2: bool = load .tmp.1\n"
        "  br %2, bb1, bb2\n"
        "bb1:\n"
        "  %3: *Box[int] = addr c\n"
        "  drop %3\n"
        "  jmp bb2\n"
        "bb2:\n"
        "  %4: bool = load .tmp\n"
        "  br %4, bb3, bb4\n"
        "bb3:\n"
        "  %5: *Box[int] = addr b\n"
        "  drop %5\n"
        "  jmp bb4\n"
        "bb4:\n"
        "  ret\n"
    );
}

int main(void) {
    test_return_constant();
    test_globals_and_init();
    test_params_and_operators();
    test_if_without_else();
    test_if_else_both_return();
    test_shadowing();
    test_calls();
    test_code_after_return();
    test_top_level_if();
    test_while_loop();
    test_short_circuit();
    test_compound_assign();
    test_char_values();
    test_conversions();
    test_negative_literals();
    test_for_loops();
    test_panic_call();
    test_arrays();
    test_slices();
    test_structs();
    test_methods();
    test_match();
    test_drops();

    printf("ir tests passed\n");
    return 0;
}
