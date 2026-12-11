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

// the first error and the help that goes with it
static void expect_help(const char *source, const char *message, const char *help) {
    Sema sema;
    expect_error(source, message);
    check_source(source, &sema);
    if (strcmp(sema.errors[0].help, help) != 0) {
        fprintf(stderr, "expected help '%s', got '%s'\n", help, sema.errors[0].help);
        assert(0);
    }
}

// every error that comes with a way to fix it
static void test_help(void) {
    expect_help("func f() { count = 1; print(cuont); }", "undefined name 'cuont'", "did you mean 'count'?");
    expect_help("func f() { print(zzzz); }", "undefined name 'zzzz'", "");
    expect_help("func f() { x = 1; x = 2; }", "cannot assign to immutable 'x'", "declare it as `mut x = ...` to change it");
    expect_help("func f(a: int) { a = 1; }", "cannot assign to immutable 'a'",
                "it cannot change, copy it into a mut variable first");
    expect_help("struct P { x: int } impl P { func set(self) { self.x = 1; } }", "cannot assign to immutable 'self'",
                "the method has to take mut self to change it");
    expect_help("struct P { name: int } func f(p: P) -> int { return p.nmae; }", "no field 'nmae' in P",
                "did you mean 'name'?");
    expect_help("func f() { s = String.new(); t = s; u = s; }", "use of moved value 's'",
                "it was moved away before, give it a new value first or lend it with & where it moved");
    expect_help("func f() -> int { }", "missing return in function 'f'",
                "every path has to end in a return, a loop never counts as one");
    expect_help("enum E { A, B } func f(e: E) { match e { E.A => { } } }", "match is missing variant 'B'",
                "add an arm for B, or a _ arm for the rest");
    expect_help("func f(p: *u8) { s = from_c(p); }", "from_c needs ikwid { } or an ikwid func",
                "nili cannot check this, wrap it in ikwid { } once you know it is safe");
    expect_help("func f() { s = String.from(\"a\"); for i in 0..2 { t = s; } }", "'s' is moved inside a loop",
                "the next round would find it gone, move it after the loop or give it a new value in the loop");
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

static void test_wrapping(void) {
    expect_ok("a: u8 = 200; b = wrapping_add(a, 100); c: i32 = wrapping_mul(7, 9); d = wrapping_sub(0, 1);");
    expect_error("x = wrapping_add(1.5, 2.0);", "expected an integer, found float");
    expect_error("x = wrapping_add(1);", "expected 2 arguments, got 1");
    expect_error("a: u8 = 1; x = wrapping_add(a, 300);", "integer literal out of range for u8");
}

static void test_size_of(void) {
    expect_ok("struct P { x: u8, y: u64 } a = size_of(P); b: uint = align_of([P; 3]) + size_of(*u8);");
    expect_ok("func f[T](x: T) -> uint { return size_of(T); } n = f(1);");
    expect_error("n = size_of(Nope);", "unknown type 'Nope'");
    expect_error("n: int = size_of(int);", "expected int, found uint");
}

static void test_packed(void) {
    expect_ok("struct A packed { x: u8, y: u64 } struct B packed { a: A, t: [u16; 3], p: *u8, c: char, b: bool } n = size_of(B);");
    expect_ok("struct A packed { x: u8, y: u64 } func f() { mut a = A { x: 1, y: 2 }; a.y += 1; y = a.y; }");
    expect_error("struct A[T] packed { x: T }", "a packed struct cannot be generic");
    expect_error("struct A packed { s: String }",
                 "a packed struct holds numbers, bool, char, pointers, arrays of them and packed structs, not String");
    expect_error("struct P { x: u8 } struct A packed { p: P }",
                 "a packed struct holds numbers, bool, char, pointers, arrays of them and packed structs, not P");
    expect_help("struct A packed { x: u8, y: u64 } func f() { a = A { x: 1, y: 2 }; r = &a.y; }",
                "cannot borrow inside packed struct A, its fields may sit on any byte",
                "copy the value out into a variable first");
    expect_error("struct A packed { t: [u8; 4] } func f() { a = A { t: [0; 4] }; s = a.t[0..2]; }",
                 "cannot slice inside packed struct A, its fields may sit on any byte");
    expect_error("struct A packed { t: [u8; 4] } func f() { a = A { t: [0; 4] }; for x in a.t { } }",
                 "cannot loop over an array inside packed struct A, its fields may sit on any byte");
    expect_help("struct A packed { x: u8, y: u64 } func f(p: *A) { q = p.y; }",
                "fields of packed struct A cannot be reached through a pointer",
                "read or write the whole struct, its fields may sit on any byte");
}

static void test_align(void) {
    expect_ok("mut t: [u64; 512] align(4096) = [0; 512]; func f() { s: [u8; 16] align(16) = [0; 16]; }");
    expect_error("t: u8 align(3) = 0;", "align needs a power of two up to 1073741824");
    expect_error("t: u8 align(0) = 0;", "align needs a power of two up to 1073741824");
    expect_error("t: u8 align(2147483648) = 0;", "align needs a power of two up to 1073741824");
}

static void test_asm(void) {
    expect_ok("ikwid func f(a: u64) -> u64 { asm(\"hlt\", \"\"); asm(\"\", \"~{memory}\"); x: u64 = asm(\"incq $0\", \"=r,0\", a); return x; }");
    expect_ok("ikwid func out(port: u16, value: u8) { asm(\"outb $1, $0\", \"{dx},{al}\", port, value); }");
    expect_ok("ikwid func f(p: *u8) -> bool { b: bool = asm(\"\", \"=r,r\", p); return b; }");
    expect_help("func f() { asm(\"hlt\", \"\"); }", "asm needs ikwid { } or an ikwid func",
                "nili cannot check this, wrap it in ikwid { } once you know it is safe");
    expect_error("ikwid func f() { asm(\"hlt\"); }", "asm takes a template and constraints, like `asm(\"hlt\", \"\")`");
    expect_error("ikwid func f(s: str) { asm(s, \"\"); }", "the asm template has to be a string literal");
    expect_error("ikwid func f() { asm(\"hlt\", 1); }", "the asm constraints has to be a string literal");
    expect_help("ikwid func f() { asm(\"\", \"=r\"); }", "asm with an \"=\" constraint needs a result",
                "give it a type, like `value: u64 = asm(...);`");
    expect_error("ikwid func f() { x: u64 = asm(\"\", \"r\", 1); }", "asm with a result needs one \"=\" constraint");
    expect_error("ikwid func f() { asm(\"\", \"r,r\", 1); }", "asm constraints take 2 values, got 1");
    expect_help("ikwid func f(a: u64) { asm(\"\", \"+r\", a); }", "asm constraints with '+' or '*' are not supported",
                "take the result with \"=r\" and pass the value in with a tied input like \"0\"");
    expect_error("ikwid func f(s: String) { asm(\"\", \"r\", s); }", "asm takes numbers, bool, char and pointers, not String");
}

static void test_pointers(void) {
    expect_ok("p: *u16 = ptr_from(0xb8000); q = p.offset(80); n = uint(q) - uint(p);");
    expect_ok("func f(p: *u32) -> u32 { ikwid { p.write(p.read() | 1); return p.offset(1).read(); } }");
    expect_ok("func handler() { } extern func stub(); a = uint(handler); b = uint(stub);");
    expect_error("func f(p: *u32) -> u32 { return p.read(); }", "reading through a pointer needs ikwid { } or an ikwid func");
    expect_error("func f(p: *u32) { p.write(1); }", "writing through a pointer needs ikwid { } or an ikwid func");
    expect_error("ikwid func f(p: *String) -> String { return p.read(); }", "cannot read String through a pointer, it owns memory");
    expect_error("func f(p: *u8) { p.poke(); }", "no method 'poke' in *u8");
    expect_error("ikwid func f(p: *u8) { p.write(1, 2); }", "expected 1 arguments, got 2");
    expect_error("ikwid func f(p: *u8) { p.write(300); }", "integer literal out of range for u8");
    expect_error("func f(p: *u8) { q = p.offset(1.5); }", "expected int, found float");
    expect_help("p = ptr_from(0xb8000);", "ptr_from has to know which pointer to make",
                "give the result a pointer type, like `p: *u8 = ptr_from(address);`");
    expect_error("p: *u8 = ptr_from(-1);", "cannot negate uint");
    expect_error("func f(p: *u8) { n = u32(p); }", "cannot convert *u8 to u32");
    expect_error("func id[T](x: T) -> T { return x; } a = uint(id);", "generic function 'id' has no address");
    expect_error("a = uint(print);", "function 'print' is not a value");
    expect_ok("struct P { x: u32 } func f(p: *P) -> *u32 { return p.x; }");
    expect_ok("struct P { x: u32 } ikwid func f(p: *P) { p.x.write(p.x.read() + 1); }");
    expect_help("struct P { x: u32 } func f(p: *P) { mut q = p; q.x = 1; }", "a field behind a pointer only changes through write",
                "write it like `p.x.write(value);`");
    expect_error("struct P { x: u32 } func f(p: *P) -> *u32 { return p.y; }", "no field 'y' in P");
    expect_error("func f(p: *u32) { q = p.x; }", "*u32 has no fields");
}

static void test_export(void) {
    // an extern func with a body is nili code that c calls by its name, nili calls it without ikwid
    expect_ok("extern func kmain(info: *u8, n: u64) -> u32 { return u32(n); } func f() { x = kmain(ptr_from(0), 2); }");
    expect_error("extern func k(s: str) { }", "c cannot pass a str to nili, take *u8 instead");
    expect_error("extern func k() -> String { return String.new(); }", "cannot get String back from c, use numbers, bool, char or pointers");
    expect_error("extern func k() -> int { }", "missing return in function 'k'");
    expect_error("extern func k() { x: u8 = 300; }", "integer literal out of range for u8");
    expect_ok("func f(s: str) -> u8 { ikwid { return s.as_ptr().read(); } }");
    expect_error("func f(s: str) -> *u8 { return s.as_ptr(); }", "as_ptr needs ikwid { } or an ikwid func");
}

static void test_ikwid(void) {
    expect_error("func print() { }", "'print' is a builtin, use ikwid func to override");
    // ikwid is the one way out of the checks: extern calls, from_c and as_ptr need it
    expect_ok("ikwid func foo() { }");
    expect_error("extern func abs2(x: i32) -> i32; func f() { x = abs2(1); }",
                 "calling extern 'abs2' needs ikwid { } or an ikwid func");
    expect_ok("extern func abs2(x: i32) -> i32; func f() { ikwid { x = abs2(1); } }");
    expect_ok("extern func abs2(x: i32) -> i32; ikwid func f() -> i32 { return abs2(1); } func g() { x = f(); }");
    expect_error("extern func getenv(n: str) -> *u8; func f() { ikwid { p = getenv(\"A\"); } s = from_c(getenv(\"B\")); }",
                 "from_c needs ikwid { } or an ikwid func");
    expect_error("func f(p: *u8) { s = from_c(p); }", "from_c needs ikwid { } or an ikwid func");
    expect_error("func f() { v: Vec[int] = Vec.new(); p = v.as_ptr(); }", "as_ptr needs ikwid { } or an ikwid func");
    expect_ok("func f(p: *u8) -> bool { return is_null(p); }");
    expect_ok("func f() -> int { ikwid { return 1; } }");
}

static void test_valid_types(void) {
    expect_ok("a: int = 1; b: float = 2.5; c: str = \"hi\"; d: bool = true;");
    expect_ok("u: uint = 18446744073709551615; i: int = 9223372036854775807;");
    expect_ok("mut x = 1; x = x * 2 - 3;");
    expect_ok("u: uint = 3; ok = 1 < u; same = u == 2;");
    expect_ok("f = -1.5; b = 1 + 2 == 3; s = \"a\" == \"b\";");
    expect_ok("func f(a: int, b: float) -> bool { x: int = a; y = b + 1.0; return x < 2; }");
    expect_ok("func add(a: int, b: int) -> int { return a + b; } x: int = add(1, 2);");
    expect_ok("func take_u(u: uint) { } func main() { take_u(1); }");
    expect_ok("func f() -> uint { return 1; }");
    expect_ok("func bigger(a: int, b: int) -> int { if a > b { return a; } else { return b; } }");
    expect_ok("func sign(x: int) -> int { if x > 0 { return 1; } else if x < 0 { return -1; } else { return 0; } }");
}

static void test_type_errors(void) {
    expect_error("x: int = \"a\";", "expected int, found str");
    expect_error("mut x = 1; x = true;", "expected int, found bool");
    expect_error("x: float = 1;", "expected float, found int");
    expect_error("x = 1 + 2.0;", "mismatched types int and float");
    expect_error("a = 1; b: uint = 2; c = a + b;", "mismatched types int and uint");
    expect_error("x = \"a\" + \"b\";", "operator not supported for str");
    expect_error("x = true < false;", "operator not supported for bool");
    expect_error("u: uint = 1; x = -u;", "cannot negate uint");
    expect_error("x = -true;", "cannot negate bool");
    expect_error("x: int = 9223372036854775808;", "integer literal out of range for int");
    expect_error("x: uint = 18446744073709551616;", "integer literal out of range for uint");
    expect_error("x: Foo = 1;", "unknown type 'Foo'");
    expect_error("func f(a: Foo) { }", "unknown type 'Foo'");
    expect_error("func f() -> Foo { }", "unknown type 'Foo'");
    expect_error("func f() { } x = f;", "function 'f' is not a value");
    expect_error("x = 1; x();", "only functions can be called");
    expect_error("func f(a: int) { b: str = a; }", "expected str, found int");
    expect_error("x = print(\"hi\");", "cannot assign void value");
    expect_error("func f() { } x = f() == f();", "operator not supported for void");
    expect_error("func f() { } print(f());", "cannot pass void value");
    expect_error("func add(a: int, b: int) -> int { return a + b; } x = add(1);", "expected 2 arguments, got 1");
    expect_error("func add(a: int, b: int) -> int { return a + b; } x = add(1, \"a\");", "expected int, found str");
    expect_error("func add(a: int, b: int) -> int { return a + b; } s: str = add(1, 2);", "expected str, found int");
    expect_error("return 1;", "return outside function");
    expect_error("func f() { return 1; }", "cannot return value from void function");
    expect_error("func f() -> int { return; }", "expected return value");
    expect_error("func f() -> int { return \"a\"; }", "expected int, found str");
    expect_error("func f() -> int { }", "missing return in function 'f'");
    expect_error("if 1 { }", "expected bool, found int");
    expect_error("func f() { } if f() { }", "expected bool, found void");
    expect_error("if true { a = 1; } print(a);", "undefined name 'a'");
    expect_error("func f(a: int) -> int { if a > 0 { return 1; } }", "missing return in function 'f'");
    expect_error("func f(a: int) -> int { if a > 0 { return 1; } else { x = 2; } }", "missing return in function 'f'");
}

static void test_expr_types(void) {
    const char *source = "u: uint = 2; x = 1 + u;";
    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    Sema sema;
    assert(sema_check(&sema, program));

    AstExpr *sum = program->stmts[1]->as.var_decl.value;
    assert(sum->type == TYPE_UINT);
    assert(sum->as.binary.left->type == TYPE_UINT);
    assert(sum->as.binary.right->type == TYPE_UINT);

    ast_program_free(program);
}

static void test_assignment_flag(void) {
    const char *source =
        "mut x = 1;\n"
        "x = 2;\n"
        "y = 3;\n"
        "func f() { mut x = 4; x = 5; }\n";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    Sema sema;
    assert(sema_check(&sema, program));

    assert(!program->stmts[0]->as.var_decl.is_assignment);
    assert(program->stmts[1]->as.var_decl.is_assignment);
    assert(!program->stmts[2]->as.var_decl.is_assignment);

    AstStmt *body = program->stmts[3]->as.func_decl.body;
    assert(!body->as.block.stmts[0]->as.var_decl.is_assignment);
    assert(body->as.block.stmts[1]->as.var_decl.is_assignment);

    ast_program_free(program);
}

static void test_loops(void) {
    expect_ok("func f() { mut i = 0; while i < 10 { i = i + 1; if i == 3 { continue; } if i == 8 { break; } } }");
    expect_ok("func f() { while true { while false { break; } continue; } }");
    expect_ok("mut n = 0; while n < 3 { n = n + 1; }");
    expect_error("func f() { while 1 { } }", "expected bool, found int");
    expect_error("func f() { break; }", "break outside loop");
    expect_error("func f() { if true { continue; } }", "continue outside loop");
    expect_error("func f() -> int { while true { return 1; } }", "missing return in function 'f'");
    expect_error("func f() { while true { x = 1; } print(x); }", "undefined name 'x'");
}

static void test_logical(void) {
    expect_ok("a = true && false; b = !a || 1 < 2; c = !(a && b);");
    expect_ok("func f(x: int) -> bool { return x > 0 && x < 10 || x == 42; }");
    expect_error("x = 1 && true;", "expected bool, found int");
    expect_error("x = true || \"a\";", "expected bool, found str");
    expect_error("x = !1.5;", "! needs a bool or an integer, found float");
    expect_error("x = -true;", "cannot negate bool");
}

static void test_bits(void) {
    expect_ok("a: u32 = 0xF0; b = a & 0x30 | 1 ^ a; c = a << 2 >> 1; d = !a; ok = a & 0x10 == 0x10;");
    expect_ok("mut x: u8 = 1; x |= 2; x &= 3; x ^= 4; x <<= 1; x >>= 1;");
    expect_ok("n = !0; m: i8 = !5;");
    expect_error("x = 1.5 & 2.0;", "operator not supported for float");
    expect_error("x = true | false;", "operator not supported for bool");
    expect_error("a: u8 = 1; b: u32 = 2; c = a << b;", "mismatched types u8 and u32");
    expect_error("mut f = 1.5; f |= 1.0;", "operator not supported for float");
    expect_error("ok = 1 & true;", "mismatched types int and bool");
}

static void test_compound_assign(void) {
    expect_ok("mut x = 1; x += 2; x -= 1; x *= 3; x /= 2; x %= 5;");
    expect_ok("mut u: uint = 1; u += 2; mut f = 1.5; f *= 2.0;");
    expect_ok("func f(n: int) { mut total = 0; total += n; }");
    expect_error("x = 1; x += 1;", "cannot assign to immutable 'x'");
    expect_error("y += 1;", "undefined name 'y'");
    expect_error("mut s = \"a\"; s += \"b\";", "operator not supported for str");
    expect_error("mut b = true; b += true;", "operator not supported for bool");
    expect_error("mut x = 1; x += 1.5;", "expected int, found float");
    expect_error("func f() { } f += 1;", "cannot assign to function 'f'");
    expect_error("mut x = 1; (x + 1) += 1;", "invalid assignment target");
}

static void test_chars(void) {
    expect_ok("c = 'a'; d: char = '😀'; e = c < d; f = c == 'a';");
    expect_ok("func f(c: char) -> bool { return c >= 'a' && c <= 'z'; }");
    expect_error("x: char = \"a\";", "expected char, found str");
    expect_error("x: int = 'a';", "expected int, found char");
    expect_error("x = 'a' + 'b';", "operator not supported for char");
    expect_error("mut c = 'a'; c += 'b';", "operator not supported for char");
    expect_error("x = 'a' == 97;", "mismatched types char and int");
}

static void test_conversions(void) {
    expect_ok("a = 5; b = float(a) / 2.0; c = int(b); d = uint(-1); e = int(d);");
    expect_ok("f = int(true); g = uint('a'); h = float('z'); i = int(int(3));");
    expect_ok("func half(n: int) -> float { return float(n) / 2.0; }");
    expect_ok("c = char('x'); s = str(\"same\"); b = bool(true);");
    expect_error("x = int(\"5\");", "cannot convert str to int");
    expect_ok("x = char(97); u: uint = 0x20AC; y = char(u);");
    expect_error("x = char(1.5);", "cannot convert float to char");
    expect_error("x = char(true);", "cannot convert bool to char");
    expect_error("x = bool(1);", "cannot convert int to bool");
    expect_error("x = str(1);", "cannot convert int to str");
    expect_error("x: int = float(1);", "expected int, found float");
}

static void test_number_literals(void) {
    expect_ok("a = 0xFF; b: uint = 0xFFFF_FFFF_FFFF_FFFF; c = 0b1010; d = 1_000; e = 1.5e3;");
    expect_ok("min = -9223372036854775808; max = 9223372036854775807;");
    expect_ok("x: int = -0x8000_0000_0000_0000;");
    expect_error("x = 9223372036854775808;", "integer literal out of range for int");
    expect_error("x = -9223372036854775809;", "integer literal out of range for int");
    expect_error("x = 0xFFFF_FFFF_FFFF_FFFF;", "integer literal out of range for int");
    expect_error("x: uint = 0x1_0000_0000_0000_0000;", "integer literal out of range for uint");
    expect_error("x: uint = -1;", "cannot negate uint");
}

static void test_for_loops(void) {
    expect_ok("func f() { mut s = 0; for i in 0..10 { s += i; if i == 5 { break; } continue; } }");
    expect_ok("func f(u: uint) { for i in 0..u { x: uint = i; } for j in 1..=3 { y: int = j; } }");
    expect_ok("func f() { for i in 0..3 { for i in 0..2 { print(i); } } }");
    expect_error("func f() { for i in 0..3 { i = 5; } }", "cannot assign to immutable 'i'");
    expect_error("func f() { for i in 0..3 { } print(i); }", "undefined name 'i'");
    expect_error("func f() { for i in 0.0..1.0 { } }", "for range needs int or uint, found float");
    expect_error("func f(u: uint) { for i in -1..u { } }", "cannot negate uint");
    expect_error("func f(u: uint, n: int) { for i in n..u { } }", "expected int, found uint");
    expect_error("func f() { for i in 0..\"a\" { } }", "for range needs int or uint, found str");
}

static void test_panic(void) {
    expect_ok("func f(n: int) -> int { if n > 0 { return n; } panic(\"no\"); }");
    expect_ok("func f() -> int { panic(\"always\"); }");
    // statements that are not expressions must not be read as one when looking for returns
    expect_ok("func f() -> int { mut x = 0; x += 1; while false { } for i in 0..1 { break; } return x; }");
    expect_ok("func f(n: int) -> int { if n > 0 { return 1; } else { panic(\"x\"); } }");
    expect_error("func f() { panic(1); }", "expected str, found int");
    expect_error("func f() { panic(); }", "expected 1 arguments, got 0");
    expect_error("func f() { x = panic(\"a\"); }", "cannot assign void value");
    expect_error(
        "ikwid func panic(msg: str) { }\nfunc f() -> int { panic(\"a\"); }",
        "missing return in function 'f'"
    );
}

static void test_no_reads_before_declaration(void) {
    expect_error("func f() { print(x); x = 1; }", "undefined name 'x'");
    expect_error("func f() { if true { x = 1; } print(x); }", "undefined name 'x'");
    expect_error("func f() { mut x = x + 1; }", "undefined name 'x'");
}

static void test_arrays(void) {
    expect_ok("x = [1, 2, 3]; y: [int; 3] = x; z: int = y[0] + x[2];");
    expect_ok("x: [uint; 2] = [1, 2]; y: [[uint; 2]; 2] = [x, [0; 2]]; e: [str; 0] = [];");
    expect_ok("mut g = [[0; 3]; 2]; g[1][2] = 5; g[0][0] += 1; u: uint = 1; g[u][u] *= 2;");
    expect_ok("func f(xs: [float; 2]) -> [float; 2] { return xs; } y = f([1.0, 2.0])[1]; n = len(f([0.0; 2]));");
    expect_ok("mut a = [1, 2]; a = [3, 4];");
    expect_error("x = [];", "cannot infer the type of an empty array");
    expect_error("x = [1, true];", "expected int, found bool");
    expect_error("x: [int; 2] = [1, 2, 3];", "expected [int; 2], found [int; 3]");
    expect_error("x: [int; 2] = [1.0, 2.0];", "expected int, found float");
    expect_error("x = 5; y = x[0];", "cannot index int");
    expect_error("x = [1]; y = x[true];", "index must be int or uint, found bool");
    expect_error("x = [1]; x[0] = 2;", "cannot assign to immutable 'x'");
    expect_error("func f() -> [int; 1] { return [1]; } f()[0] = 2;", "invalid assignment target");
    expect_error("mut x = [\"a\"]; x[0] += \"b\";", "operator not supported for str");
    expect_error("x = [1]; y = x == x;", "operator not supported for [int; 1]");
    expect_error("print([1, 2]);", "cannot print [int; 2]");
    expect_error("y = len(5);", "len needs an array, slice, Vec, Map or string, found int");
    expect_error("y = len();", "expected 1 arguments, got 0");
    expect_error("func f() { } x = [f()];", "cannot put a void value in an array");
    expect_error("x: [int; 99999999999999999999] = [];", "array length out of range");
}

static void test_slices(void) {
    expect_ok("x = [1, 2, 3]; s: []int = x[..]; t = s[1..]; n: int = len(t) + t[0];");
    expect_ok("func sum(xs: []float) -> float { return xs[0]; } y = sum([1.0, 2.0][..1]);");
    expect_ok("u: uint = 1; x = [[1], [2]]; s = x[u..][0][..];");
    expect_error("x = [1]; s: []uint = x[..];", "expected []uint, found []int");
    expect_error("x = 5; s = x[1..];", "cannot slice int");
    expect_error("x = [1]; s = x[..1.5];", "index must be int or uint, found float");
    expect_error("x = [1]; mut s = x[..]; s[0] = 2;", "cannot assign through a slice, slices are read only");
    expect_error("x = [1]; s = x[..]; y = s == s;", "operator not supported for []int");
    expect_error("func f(xs: []int) { } f([1, 2]);", "expected []int, found [int; 2]");
}

static void test_structs(void) {
    expect_ok("struct P { x: int, y: uint } p = P { y: 1, x: -1 }; a: int = p.x; b: uint = p.y;");
    expect_ok("func f(l: Line) -> P { return l.end; } struct Line { start: P, end: P } struct P { x: int }");
    expect_ok("struct P { x: int } mut ps = [P { x: 1 }; 2]; ps[1].x += 2; s = ps[..]; n = s[0].x;");
    expect_ok("struct Node { kids: []Node, id: int } leaves: [Node; 0] = []; n = Node { kids: leaves[..], id: 1 };");
    expect_error("struct P { x: int } p = P { x: 1 }; p.x = 2;", "cannot assign to immutable 'p'");
    expect_error("struct P { x: int } p = P { };", "missing field 'x' in P");
    expect_error("struct P { x: int } p = P { x: 1, x: 2 };", "field 'x' is given twice");
    expect_error("struct P { x: int } p = P { x: 1, z: 2 };", "no field 'z' in P");
    expect_error("struct P { x: int } p = P { x: true };", "expected int, found bool");
    expect_error("struct P { x: int } p = P { x: 1 }; y = p.z;", "no field 'z' in P");
    expect_error("x = 1; y = x.z;", "int has no fields");
    expect_error("p = Q { x: 1 };", "unknown struct 'Q'");
    expect_error("struct P { x: int, x: int }", "field 'x' is already declared");
    expect_error("struct P { q: Q } struct Q { ps: [P; 2] }", "struct 'P' contains itself");
    expect_error("struct P { p: P }", "struct 'P' contains itself");
    expect_error("struct P { x: Nope }", "unknown type 'Nope'");
    expect_error("struct P { x: int } y = P;", "'P' is a type, not a value");
    expect_error("struct P { x: int } P = 1;", "cannot assign to type 'P'");
    expect_error("struct P { x: int } func P() { }", "'P' is already declared");
    expect_error("func f() { struct P { x: int } }", "structs can only be declared at top level");
    expect_error("struct P { x: int } a = P { x: 1 }; b = a == a;", "operator not supported for P");
    expect_error("struct P { x: int } print(P { x: 1 });", "cannot print P");
    expect_error("struct P { x: int } s = [P { x: 1 }][..]; mut t = s; t[0].x = 2;",
                 "cannot assign through a slice, slices are read only");
}

static void test_methods(void) {
    const char *point = "struct P { x: int } impl P { func get(self) -> int { return self.x; } "
                        "func set(mut self, v: int) { self.x = v; } func zero() -> P { return P { x: 0 }; } "
                        "func len(self) -> int { return 1; } } ";
    char source[512];

    const char *ok[] = {
        "mut p = P.zero(); p.set(2); n: int = p.get() + p.len() + len([1]);",
        "func f() -> int { return P.zero().get(); }",
        "mut ps = [P.zero(); 2]; ps[1].set(3); struct W { p: P } mut w = W { p: P.zero() }; w.p.set(1);",
        "func get() -> int { return 2; } n = get();"
    };
    for (size_t i = 0; i < 4; i++) {
        snprintf(source, sizeof(source), "%s%s", point, ok[i]);
        expect_ok(source);
    }

    const char *bad[] = {
        "p = P.zero(); p.set(1);",
        "P.zero().set(1);",
        "p = P.zero(); n = p.nope();",
        "n = P.get();",
        "p = P.zero(); q = p.zero();",
        "x = 1; y = x.get();",
        "mut p = P.zero(); p.set(true);",
        "impl P { func get(self) -> int { return 0; } }",
        "impl Q { func a() { } }",
        "func f() { impl P { } }",
        "impl P { func bad(self) { self.x = 1; } }",
        "impl P { func bad() -> int { return self.x; } }"
    };
    const char *messages[] = {
        "cannot call a mut method on immutable 'p'",
        "a mut method needs a variable it can change",
        "no method 'nope' in P",
        "method 'get' needs a P value to call it on",
        "method 'zero' has no self, call it as P.zero",
        "no method 'get' in int",
        "expected int, found bool",
        "method 'get' is already declared for P",
        "unknown type 'Q'",
        "impl blocks can only be at top level",
        "cannot assign to immutable 'self'",
        "undefined name 'self'"
    };
    for (size_t i = 0; i < 12; i++) {
        snprintf(source, sizeof(source), "%s%s", point, bad[i]);
        expect_error(source, messages[i]);
    }
}

static void test_enums(void) {
    const char *shape = "enum S { Dot, Box(int, int), Named(str) } ";
    char source[512];

    const char *ok[] = {
        "s = S.Box(1, 2); t: S = S.Dot; u = [S.Named(\"a\"), s];",
        ("func area(s: S) -> int { match s { S.Box(w, h) => { return w * h; } S.Dot => { return 0; } "
         "S.Named(_) => { return 1; } } }"),
        "func f(s: S) -> int { match s { S.Dot => { return 0; } _ => { return 1; } } }",
        "impl S { func dot() -> S { return S.Dot; } func id(self) -> S { return self; } } x = S.dot().id();",
        "enum List { Nil, Items([]List) } enum Wrap { One(S) }"
    };
    for (size_t i = 0; i < 5; i++) {
        snprintf(source, sizeof(source), "%s%s", shape, ok[i]);
        expect_ok(source);
    }

    const char *bad[] = {
        "s = S.Nope;",
        "s = S.Box;",
        "s = S.Box(1);",
        "s = S.Dot();",
        "s = S.Box(1, true);",
        "s = S.Dot; match s { S.Dot => { } }",
        "s = S.Dot; match s { S.Dot => { } S.Dot => { } _ => { } }",
        "s = S.Dot; match s { _ => { } S.Dot => { } }",
        "s = S.Dot; match s { S.Box(a) => { } _ => { } }",
        "s = S.Dot; match s { T.Dot => { } _ => { } }",
        "s = S.Dot; match s { S.Named(n) => { n = \"b\"; } _ => { } }",
        "x = 1; match x { _ => { } }",
        "func f(s: S) -> int { match s { S.Dot => { return 0; } _ => { } } }",
        "enum S { A }",
        "enum E { A, A }",
        "enum E { A(E) }",
        "s = S.Dot; t = s == s;",
        "s = S.Dot; y = s.x;"
    };
    const char *messages[] = {
        "no variant 'Nope' in S",
        "variant 'Box' takes 2 values, use S.Box(...)",
        "variant 'Box' takes 2 values, got 1",
        "variant 'Dot' takes 0 values, got 0",
        "expected int, found bool",
        "match is missing variant 'Box'",
        "variant 'Dot' is already matched",
        "unreachable arm after '_'",
        "variant 'Box' has 2 values, the pattern binds 1",
        "expected a S pattern, found 'T'",
        "cannot assign to immutable 'n'",
        "cannot match on int",
        "missing return in function 'f'",
        "'S' is already declared",
        "variant 'A' is already declared",
        "enum 'E' contains itself",
        "operator not supported for S",
        "S has no fields"
    };
    for (size_t i = 0; i < 18; i++) {
        snprintf(source, sizeof(source), "%s%s", shape, bad[i]);
        expect_error(source, messages[i]);
    }
}

static void test_option_result(void) {
    expect_ok("a = Some(1); b: Option[int] = a; c: Option[int] = None; d: Option[uint] = Some(2);");
    expect_ok("r: Result[int, str] = Ok(1); e: Result[int, str] = Err(\"bad\"); xs = [Some(1), None];");
    expect_ok("func f() -> Result[[int; 2], str] { return Ok([1, 2]); } func g(o: Option[str]) { } g(None);");
    expect_ok("func f(o: Option[int]) -> int { match o { Some(n) => { return n; } None => { return 0; } } }");
    expect_ok("func Some(x: int) -> int { return x; } y: int = Some(1);");
    expect_ok("a: Option[int] = Some(1); b: Option[int] = a; c: Option[uint] = Some(1);");
    expect_error("a = None;", "cannot infer the type of None, write the Option type out");
    expect_error("a = Ok(1);", "cannot infer the type of Ok(...), write the Result type out");
    expect_error("a = Some();", "Some takes 1 value, got 0");
    expect_error("a: Option[int] = Some(true);", "expected int, found bool");
    expect_error("a: Result[int, str] = Err(1);", "expected str, found int");
    expect_error("a: Option[int] = Some(1); b: Option[uint] = a;", "expected Option[uint], found Option[int]");
    expect_error("a: Option[int, str] = None;", "Option takes 1 types, got 2");
    expect_error("a: Maybe[int] = None;", "unknown generic type 'Maybe'");
    expect_error("a = Some(1); match a { Some(x) => { } }", "match is missing variant 'None'");
    expect_error("a = Some(1); match a { Ok(x) => { } _ => { } }", "no variant 'Ok' in Option[int]");
    expect_error("func f() { } a = Some(f());", "cannot put a void value in Some");
}

static void test_ownership(void) {
    expect_ok("func f() { mut b = box(1); *b = 2; *b += 1; n: int = *b; c: Box[int] = b; }");
    expect_ok("struct P { x: int } func f() { b = box(P { x: 1 }); n = b.x; mut m = box(P { x: 2 }); m.x = 3; }");
    expect_ok("func f(b: Box[int]) -> Box[int] { return b; } func g() { x = f(box(1)); y = f(x); }");
    expect_ok("func f(c: bool) { b = box(1); if c { d = b; return; } e = b; }");
    expect_ok("func f() { mut b = box(1); g = b; b = box(2); h = b; }");
    expect_ok("struct N { next: Option[Box[N]] } n = N { next: Some(box(N { next: None })) };");
    expect_ok("func f(o: Option[Box[int]]) -> int { match o { Some(b) => { return *b; } None => { return 0; } } }");
    expect_ok("x: Box[Box[int]] = box(box(1)); y = **x;");
    expect_error("func f() { b = box(1); c = b; d = b; }", "use of moved value 'b'");
    expect_error("func f(c: bool) { b = box(1); if c { d = b; } e = b; }", "use of moved value 'b'");
    expect_error("func f(c: bool) { b = box(1); if c { d = b; } else { e = b; } g = *b; }", "use of moved value 'b'");
    expect_error("func f() { b = box(1); for i in 0..2 { c = b; } }", "'b' is moved inside a loop");
    expect_error("func f() { b = box(1); while true { c = b; } }", "'b' is moved inside a loop");
    expect_error("struct P { b: Box[int] } p = P { b: box(1) }; c = p.b;", "cannot move out of global 'p'");
    expect_error("bs = [box(1)]; c = bs[0];", "cannot move Box[int] out of here, it owns memory");
    expect_error("b = box(box(1)); c = *b;", "cannot move Box[int] out of here, it owns memory");
    expect_error("g = box(1); func f() { c = g; }", "cannot move out of global 'g'");
    expect_error("func f() -> Box[int] { return box(1); } n = *f();", "store this Box[int] in a variable first, it owns memory");
    expect_error("b = box(1); *b = 2;", "cannot assign to immutable 'b'");
    expect_error("func f() { mut b = box(1); c = b; *b = 2; }", "use of moved value 'b'");
    expect_error("x = 1; y = *x;", "cannot dereference int");
    expect_error("x: Box[int, int] = box(1);", "Box takes 1 types, got 2");
    expect_error("func f() { } b = box(f());", "cannot box a void value");
    expect_error("b = box(1); c = b == b;", "operator not supported for Box[int]");
    expect_error("struct P { b: Box[int] } impl P { func take(self) { } } func f() { p = P { b: box(1) }; p.take(); p.take(); }",
                 "use of moved value 'p'");
    expect_error("func f() { o = Some(box(1)); match o { Some(b) => { } None => { } } match o { _ => { } } }",
                 "use of moved value 'o'");
}

static void test_references(void) {
    expect_ok("func f(n: &mut int) { *n += 1; } func g() { mut x = 1; f(&mut x); }");
    expect_ok("struct P { x: int } func f(p: &P) -> int { return p.x; } p = P { x: 1 }; n = f(&p);");
    expect_ok("func f(a: &mut [int; 2]) { a[0] = len(a); } mut a = [1, 2]; f(&mut a);");
    expect_ok("func f(b: &Box[int]) -> int { return **b; } func g() { b = box(1); n = f(&b); m = f(&b); }");
    expect_error("func f(n: &int) { *n = 2; }", "cannot change anything through 'n', it is not a &mut reference");
    expect_error("struct P { x: int } func f(p: &P) { p.x = 2; }", "cannot change anything through 'p', it is not a &mut reference");
    expect_error("func f(n: &mut int) { } x = 1; f(&mut x);", "cannot borrow immutable 'x' as mutable");
    expect_error("func f(n: &mut int) { } mut x = 1; f(&x);", "expected &mut int, found &int");
    expect_error("func f() { r = &1; }", "can only borrow a variable or a part of one");
    expect_error("func f() { x = 1; r = &x; }", "references can only be passed to functions, cannot keep &int");
    expect_error("func f(n: &int) { m = n; }", "references can only be passed to functions, cannot keep &int");
    expect_error("func f() { x = 1; b = box(&x); }", "references can only be passed to functions, cannot keep &int");
    expect_error("func f(n: &int) { } func g(n: &int) { f(&n); }", "cannot borrow &int");
    expect_error("func f(b: &Box[int]) { } func g() { b = box(1); c = b; f(&b); }", "use of moved value 'b'");
    expect_error("func f(b: &Box[int]) { c = *b; }", "cannot move Box[int] out of here, it owns memory");
}

static void test_borrows(void) {
    expect_ok("func f(a: &int, b: &int) { } func g() { x = 1; f(&x, &x); }");
    expect_ok("func f(a: &mut int, b: &mut int) { } func g() { mut x = 1; mut y = 2; f(&mut x, &mut y); }");
    expect_ok("struct P { a: int, b: int } func f(a: &mut int, b: int) { } func g() { mut p = P { a: 1, b: 2 }; f(&mut p.a, p.a); }");
    expect_ok("func f(a: &mut int) { } func g() { mut x = 1; f(&mut x); f(&mut x); }");
    expect_error("func f(a: &mut int, b: &int) { } func g() { mut x = 1; f(&mut x, &x); }",
                 "cannot borrow 'x' as mutable while it is also borrowed");
    expect_error("func f(a: &mut int, b: &mut int) { } func g() { mut x = [1, 2]; f(&mut x[0], &mut x[1]); }",
                 "cannot borrow 'x' as mutable more than once in a call");
    expect_error("func f(a: &int, b: Box[int]) { } func g() { b = box(1); f(&*b, b); }",
                 "cannot move 'b' while it is borrowed");
    expect_error("struct P { x: int } impl P { func set(mut self, n: &int) { } } func g() { mut p = P { x: 1 }; p.set(&p.x); }",
                 "cannot borrow 'p' as mutable while it is also borrowed");
    expect_error("func f(a: &mut int, b: &int) { } func g(r: &mut int) { f(&mut *r, &*r); }",
                 "cannot borrow 'r' as mutable while it is also borrowed");
    expect_error("g = box(1); func f(a: &int) { } func h() { f(&*g); }", "cannot borrow inside the box of global 'g'");
    expect_ok("g = 1; func f(a: &int) { } func h() { f(&g); }");
}

static void test_defer(void) {
    expect_ok("func f() { x = 1; defer print(x); defer { for i in 0..2 { if i == 1 { break; } } } }");
    expect_ok("func f() { mut b = box(1); defer print(*b); b = box(2); }");
    expect_error("defer print(1);", "defer outside function");
    expect_error("func f() -> int { defer { return 1; } return 0; }", "cannot return from inside a defer");
    expect_error("func f() { for i in 0..2 { defer { break; } } }", "cannot break out of a defer");
    expect_error("func f() { b = box(1); defer { c = b; } }", "cannot move 'b' inside a defer");
    expect_error("func f() { b = box(1); defer print(*b); c = b; }", "cannot move 'b', a defer still uses it");
}

static void test_strings(void) {
    expect_ok("func f() { mut s = String.from(\"a\"); s.push(\"b\"); t = s.clone(); s.push(t); print(s, t, len(s)); }");
    expect_ok("func f(s: &String) -> bool { return *s == \"x\" && s.contains(\"x\"); }");
    expect_ok("func f() -> Option[int] { s = String.new(); return s.find(\"a\"); }");
    expect_error("func f() { s = String.from(\"a\"); t = s; print(s); }", "use of moved value 's'");
    expect_ok("func f() { print(String.from(\"x\")); }");
    expect_error("func f() { b = String.from(\"x\") == \"x\"; }", "store this String in a variable first, it owns memory");
    expect_error("func f() { s = String.new(); s.push(\"x\"); }", "cannot call a mut method on immutable 's'");
    expect_error("func f() { s = String.from(1); }", "expected str, found int");
    expect_error("func f() { s = String.new(); s.nope(); }", "no method 'nope' in String");
    expect_error("func f() { s = String.new(); t: str = s; }", "expected str, found String");
    expect_error("func f() { b = true < false; }", "operator not supported for bool");
    expect_ok("func f() { s = String.new(); b = s < s && \"a\" >= s; }");
}

static void test_generics(void) {
    expect_ok("func id[T](x: T) -> T { return x; } func f() { a: uint = id(1); b = id(\"x\"); c = id(String.new()); }");
    expect_ok("struct P[T] { x: T } impl P[T] { func get(self) -> T { return self.x; } } func f() -> int { return P { x: 1 }.get(); }");
    expect_ok("enum E[T] { A, B(T) } func f() { a: E[int] = E.A; b = E.B(true); }");
    expect_ok("func none[T]() -> Option[T] { return None; } func f() { x: Option[int] = none(); }");
    expect_error("func none[T]() -> Option[T] { return None; } func f() { x = none(); }", "cannot infer type parameter 'T'");
    expect_error("func p[T](a: T, b: T) {} func f() { p(1, true); }", "type parameter 'T' is both int and bool");
    expect_error("struct P[T] { x: T } func f(p: P) {}", "'P' needs type arguments, like P[...]");
    expect_error("struct P[T] { x: T } func f(p: P[int, int]) {}", "P takes 1 types, got 2");
    expect_error("struct P[T] { p: P[T] } func f(p: Option[P[int]]) {}", "P[int] contains itself");
    expect_error("struct P[T] { x: T } impl P { func f(self) {} }", "impl P needs 1 type parameters, like impl P[T]");
    expect_error("struct P { x: int } impl P[T] {}", "'P' is not generic");
    expect_error("struct P { x: int } impl P { func f[T](self) {} }", "methods cannot have type parameters yet");
    expect_error("func f[T, T]() {}", "type parameter 'T' is already declared");
    expect_error("func main[T]() {}", "main cannot be generic");
    expect_error("func f[T](x: T) { f(box(x)); } func g() { f(1); }",
                 "too many generic copies, does a generic use itself with ever bigger types?");
    expect_error("enum E[T] { A, B(T) } func f() { a = E.A; }", "cannot infer the types of E here, write the type out");
    // templates are checked per copy, so the body fails only for the types it does not fit
    expect_ok("func add[T](a: T, b: T) -> T { return a + b; } func f() -> int { return add(1, 2); }");
    expect_error("func add[T](a: T, b: T) -> T { return a + b; } func f() { add(true, false); }",
                 "operator not supported for bool");
}

static void test_vec(void) {
    expect_ok("func f() { mut v: Vec[int] = Vec.new(); v.push(1); v[0] = 2; x = v.pop(); n = len(v) + v.remove(0); }");
    expect_ok("func f(v: &mut Vec[String]) { v.push(String.new()); v[0].push(\"x\"); b = v.contains(\"x\"); }");
    expect_ok("func f() { v: Vec[uint] = Vec.from([1, 2]); w = v.clone(); }");
    expect_error("func f() { v = Vec.new(); }", "cannot infer the type of Vec.new(), write the Vec type out");
    expect_error("func f() { v = Vec.from([1]); v.push(2); }", "cannot call a mut method on immutable 'v'");
    expect_error("func f(v: &Vec[int]) { v.push(2); }", "cannot change anything through 'v', it is not a &mut reference");
    expect_error("func f() { v = Vec.from([String.new()]); s = v[0]; }", "cannot move String out of here, it owns memory");
    expect_error("func f() { v = Vec.from([String.new()]); w = v.clone(); }", "cannot clone Vec[String] yet, its items own memory");
    expect_error("func f() { v = Vec.from([[1]]); b = v.contains([1]); }", "cannot search a Vec[[int; 1]], its items cannot be compared");
    expect_error("func f(x: &int) { v = Vec.from([x]); }", "references can only be passed to functions, cannot keep [&int; 1]");
    expect_error("func f() { v = Vec.from([1]); s = v[..]; }", "cannot slice Vec[int]");
    expect_error("func f() { v = Vec.from([[1]]); s = v[0][..]; }", "cannot slice inside a Box or Vec, it may move or be freed");
    expect_error("func f() { b = box([1]); s = b[..]; }", "cannot slice inside a Box or Vec, it may move or be freed");
    expect_error("func f() { v = Vec.from(1); }", "Vec.from needs an array, found int");
    expect_error("func g(a: &mut Vec[int], b: &int) {} func f() { mut v = Vec.from([1]); g(&mut v, &v[0]); }",
                 "cannot borrow 'v' as mutable while it is also borrowed");
}

static void test_sized(void) {
    expect_ok("func f() { a: i8 = -128; b: u8 = 255; c: u32 = u32(a) + 1; d: f32 = 1.5; e = float(d); g: i64 = 1; h: int = g; }");
    expect_error("func f() { a: u8 = 256; }", "integer literal out of range for u8");
    expect_error("func f() { a: i8 = -129; }", "integer literal out of range for i8");
    expect_error("func f(a: i32, b: int) { c = a + b; }", "mismatched types i32 and int");
    expect_error("func f(a: u16) { b = -a; }", "cannot negate u16");
    expect_error("func f(a: f32) { b: float = a; }", "expected float, found f32");
}

static void test_extern(void) {
    expect_ok("extern func getenv(n: str) -> *u8; ikwid func f() { p = getenv(\"HOME\"); b = is_null(p) || p == p; s = from_c(p); }");
    expect_error("struct P { x: int } extern func f(p: P);", "cannot pass P to c, use numbers, bool, char, str or pointers");
    expect_error("extern func f() -> str;", "cannot get str back from c, use numbers, bool, char or pointers");
    expect_error("extern func f[T](x: T);", "extern functions cannot be generic");
    expect_error("func f() { x = is_null(5); }", "expected a pointer, found int");
}

static void test_loops_and_refs(void) {
    expect_ok("func f(v: &Vec[int], s: &String) { for x in v { y = x + 1; } for c in s { d = c; } for b in [true] { } }");
    expect_error("func f() { for x in 5 { } }", "cannot loop over int, only over arrays, slices, Vec and strings");
    expect_error("func f(v: Vec[String]) { for s in v { } }", "cannot move String out of here, it owns memory");
    expect_ok("enum E { A(String), B(Box[E]) } func f(e: &E) -> int { match e { E.A(s) => { return len(s); } "
              "E.B(inner) => { return f(inner); } } }");
    expect_error("enum E { A(int) } func f(e: &mut E) { match e { E.A(n) => {} } }",
                 "cannot match through &mut E yet, use a & reference");
    expect_ok("struct S { v: Vec[int] } impl S { func n(&self) -> int { return len(self.v); } } "
              "func f() { s = S { v: Vec.new() }; a = s.n(); b = s.n(); }");
    expect_error("struct S { v: Vec[int] } impl S { func take(self) -> int { return 1; } } "
                 "func f() { s = S { v: Vec.new() }; a = s.take(); b = s.take(); }", "use of moved value 's'");
}

static void test_text(void) {
    expect_ok("func f(s: str) { c: Vec[char] = s.chars(); b: Vec[u8] = s.bytes(); x = s.contains(\"a\"); t = s.clone(); }");
    expect_error("func f(s: str) { s.push(\"a\"); }", "no method 'push' in str");
}

static void test_field_move(void) {
    const char *types = "struct I { s: String } struct O { i: I, t: String } ";
    char source[512];
    snprintf(source, sizeof(source), "%sfunc f(o: O) -> String { return o.i.s; }", types);
    expect_ok(source);
    snprintf(source, sizeof(source), "%sfunc f(o: O) -> String { s = o.t; return o.i.s; }", types);
    expect_error(source, "use of moved value 'o'");
    snprintf(source, sizeof(source), "%simpl O { func f(mut self) -> String { return self.t; } }", types);
    expect_error(source, "cannot move out of 'self', it belongs to the caller");
    snprintf(source, sizeof(source), "%sfunc f(v: Vec[O]) -> String { return v[0].t; }", types);
    expect_error(source, "cannot move String out of here, it owns memory");
}

static void test_enum_equal(void) {
    expect_ok("enum K { A, B } func f(k: K) -> bool { return k == K.A || k != K.B; }");
    expect_error("enum S { A(int), B } func f(s: S) -> bool { return s == S.B; }", "operator not supported for S");
}

static void test_as_ptr(void) {
    expect_ok("ikwid func f() { v: Vec[*u8] = Vec.new(); p: **u8 = v.as_ptr(); }");
    expect_error("ikwid func f() { v: Vec[int] = Vec.new(); p: *u8 = v.as_ptr(); }", "expected *u8, found *int");
}

static void test_try(void) {
    expect_ok("func f() -> Option[int] { return Some(1); } func g() -> Option[bool] { x: int = f()?; return Some(x > 0); }");
    expect_ok("func f() -> Result[String, int] { return Err(1); } func g() -> Result[int, int] { s = f()?; return Ok(len(s)); }");
    expect_error("func f() -> int { x = 1?; return x; }", "? needs an Option or a Result, found int");
    expect_error("func f() -> Option[int] { return None; } func g() -> int { return f()?; }",
                 "? on an Option needs the function to return an Option");
    expect_error("func f() -> Result[int, int] { return Ok(1); } func g() -> Result[int, bool] { return Ok(f()?); }",
                 "? on a Result needs the function to return a Result with error int");
}

static void test_lend(void) {
    expect_ok("func f(s: str) -> int { return len(s); } func g(s: str) -> int { return f(s); } "
              "func h() { s = String.from(\"a\"); f(s); g(&s); f(s.clone()); print(s); }");
    expect_ok("func f(s: str) -> int { if len(s) > 0 { return f(s); } return 0; } func h() { s = String.new(); f(s); }");
    expect_error("struct W { t: str } func f(s: str) -> W { return W { t: s }; } func h() { s = String.new(); f(s); }",
                 "'s' is kept by the function, pass a str or make it take String");
    expect_error("func k(s: str) -> str { t = s; return t; } func f(s: str) -> str { return k(s); } "
                 "func h() { s = String.new(); f(s); }", "'s' is kept by the function, pass a str or make it take String");
}

static void test_map(void) {
    expect_ok("func f() { mut m: Map[String, int] = Map.new(); m.insert(String.from(\"a\"), 1); m[\"a\"] += 1; "
              "b = m.contains(\"a\") && m.get(\"a\").is_some(); r = m.remove(\"a\"); k: Vec[String] = m.keys(); n = len(m); }");
    expect_ok("func f(m: &mut Map[int, Vec[int]]) { m[1].push(2); m.clear(); }");
    expect_error("func f(m: Map[float, int]) {}", "Map keys must be integers, char, bool, str or String, found float");
    expect_error("func f() { m = Map.new(); }", "cannot infer the type of Map.new(), write the Map type out");
    expect_error("func f(m: Map[int, String]) { x = m.get(1); }", "cannot get a String out of Map[int, String], use map[key] or remove");
    expect_error("func f(m: Map[int, int]) { m.insert(1, 2); }", "cannot call a mut method on immutable 'm'");
    expect_error("func f(mut_m: Map[String, int]) { b = mut_m.contains(1); }", "expected str or String, found int");
    expect_error("func f() { mut m: Map[String, int] = Map.new(); m.insert(\"a\", 1); }", "expected String, found str");
    expect_error("func f(m: Map[String, String]) { s = m[\"a\"]; }", "cannot move String out of here, it owns memory");
    expect_error("func f(m: Map[int, int]) { m.nope(); }", "no method 'nope' in Map[int, int]");
}

static void test_io(void) {
    expect_ok("func f() { p = arg(1); r = read_file(p); w: Result[int, String] = write_file(p, \"x\"); }");
    expect_ok("func f() -> Option[String] { n: int = arg_count(); return read_line(); }");
    expect_error("func f() { r = read_file(1); }", "expected str, found int");
    expect_error("func f() { s: String = read_line(); }", "expected String, found Option[String]");
    expect_error("func f() { a = arg(\"x\"); }", "expected int, found str");
}

static void test_stdlib(void) {
    expect_ok("func f(o: Option[int], r: Result[int, String]) -> int { return o.unwrap_or(1) + r.unwrap() + abs(-1); }");
    expect_ok("func f(o: Option[Box[int]]) -> bool { a = o.is_some(); b = o.is_none(); c = o.unwrap(); return a; }");
    expect_ok("x: float = max(1.0, 2.5); y = min(3, 4); z: Option[float] = parse_float(\"1\");");
    expect_error("func f(o: Option[int]) { b = o.is_ok(); }", "no method 'is_ok' in Option[int]");
    expect_error("func f(r: Result[int, int]) { b = r.is_some(); }", "no method 'is_some' in Result[int, int]");
    expect_error("func f(o: Option[Box[int]]) { a = o.unwrap(); b = o.unwrap(); }", "use of moved value 'o'");
    expect_error("func f(o: Option[int]) { a = o.unwrap_or(\"x\"); }", "expected int, found str");
    expect_error("func f(o: Option[int]) { a = o.unwrap(1); }", "expected 0 arguments, got 1");
    expect_error("a = abs(true);", "expected a number, found bool");
    expect_error("a = min(1, 2.0);", "expected int, found float");
    expect_error("a = max(1);", "expected 2 arguments, got 1");
    expect_ok("func f() { max = 3; print(max); }");
    expect_ok("func f() -> String { s = String.new(); t = to_string(s); return to_string(1.5); }");
    expect_error("func f() { s = to_string([1]); }", "cannot turn [int; 1] into a string");
    expect_error("func f() { s = to_string(); }", "expected 1 arguments, got 0");
}

static void test_error_position(void) {
    Sema sema;
    assert(!check_source("a = 1;\nprint(b);", &sema));
    assert(sema.error_line == 2);
    assert(sema.error_column == 7);
}

static void test_many_errors(void) {
    Sema sema;
    // every broken function is reported, the first error stays in the plain fields
    assert(!check_source("func a() -> int { return true; }\nfunc b() { x = y; }\nfunc c() {}", &sema));
    assert(sema.error_count == 2 && sema.error_line == 1);
    assert(strcmp(sema.errors[1].message, "undefined name 'y'") == 0 && sema.errors[1].line == 2);

    // a broken global stops there, everything after it would only miss it
    assert(!check_source("x: int = true;\nfunc f() { y = x; }", &sema));
    assert(sema.error_count == 1);
}

int main(void) {
    test_valid_programs();
    test_many_errors();
    test_name_errors();
    test_declaration_errors();
    test_wrapping();
    test_size_of();
    test_pointers();
    test_packed();
    test_align();
    test_asm();
    test_export();
    test_ikwid();
    test_help();
    test_valid_types();
    test_type_errors();
    test_expr_types();
    test_assignment_flag();
    test_loops();
    test_bits();
    test_logical();
    test_compound_assign();
    test_chars();
    test_conversions();
    test_number_literals();
    test_for_loops();
    test_panic();
    test_no_reads_before_declaration();
    test_arrays();
    test_slices();
    test_structs();
    test_methods();
    test_enums();
    test_option_result();
    test_ownership();
    test_references();
    test_borrows();
    test_defer();
    test_strings();
    test_generics();
    test_vec();
    test_map();
    test_sized();
    test_extern();
    test_text();
    test_lend();
    test_try();
    test_as_ptr();
    test_enum_equal();
    test_field_move();
    test_loops_and_refs();
    test_io();
    test_stdlib();
    test_error_position();

    printf("sema tests passed\n");
    return 0;
}
