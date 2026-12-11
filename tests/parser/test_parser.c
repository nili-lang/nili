#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <nili/parser.h>

static void assert_token_text(Token token, const char *expected) {
    assert(token.length == strlen(expected));
    assert(memcmp(token.start, expected, token.length) == 0);
}

static void test_basic_program(void) {
    const char *source =
        "name = \"Tuna\";\n"
        "mut money: int = 123;\n"
        "ikwid func print(msg: str) {\n"
        "    return;\n"
        "}\n";

    Lexer lexer;
    lexer_init(&lexer, source);

    Parser parser;
    parser_init(&parser, &lexer);

    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);
    assert(!parser.had_error);
    assert(program->count == 3);

    AstStmt *s0 = program->stmts[0];
    assert(s0->kind == AST_STMT_VAR_DECL);
    assert(!s0->as.var_decl.is_mutable);
    assert(!s0->as.var_decl.has_type);
    assert_token_text(s0->as.var_decl.name, "name");
    assert(s0->as.var_decl.value->kind == AST_EXPR_STRING);
    assert_token_text(s0->as.var_decl.value->as.literal.token, "\"Tuna\"");

    AstStmt *s1 = program->stmts[1];
    assert(s1->kind == AST_STMT_VAR_DECL);
    assert(s1->as.var_decl.is_mutable);
    assert(s1->as.var_decl.has_type);
    assert_token_text(s1->as.var_decl.name, "money");
    assert(s1->as.var_decl.type->name.type == TOKEN_TYPE_INT);
    assert(s1->as.var_decl.value->kind == AST_EXPR_INT);
    assert_token_text(s1->as.var_decl.value->as.literal.token, "123");

    AstStmt *s2 = program->stmts[2];
    assert(s2->kind == AST_STMT_FUNC_DECL);
    assert(s2->as.func_decl.is_ikwid);
    assert(!s2->as.func_decl.has_return_type);
    assert_token_text(s2->as.func_decl.name, "print");
    assert(s2->as.func_decl.param_count == 1);
    assert_token_text(s2->as.func_decl.params[0].name, "msg");
    assert(s2->as.func_decl.params[0].type->name.type == TOKEN_TYPE_STR);
    assert(s2->as.func_decl.body->kind == AST_STMT_BLOCK);
    assert(s2->as.func_decl.body->as.block.count == 1);
    assert(s2->as.func_decl.body->as.block.stmts[0]->kind == AST_STMT_RETURN);
    assert(s2->as.func_decl.body->as.block.stmts[0]->as.ret.value == NULL);

    ast_program_free(program);
}

static void test_function_expressions_and_precedence(void) {
    const char *source =
        "func add(a: int, b: int) -> int {\n"
        "    print(\"hello\");\n"
        "    return -a + b * 2;\n"
        "}\n";

    Lexer lexer;
    lexer_init(&lexer, source);

    Parser parser;
    parser_init(&parser, &lexer);

    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);
    assert(!parser.had_error);
    assert(program->count == 1);

    AstStmt *fn = program->stmts[0];
    assert(fn->kind == AST_STMT_FUNC_DECL);
    assert(!fn->as.func_decl.is_ikwid);
    assert(fn->as.func_decl.has_return_type);
    assert(fn->as.func_decl.return_type->name.type == TOKEN_TYPE_INT);
    assert(fn->as.func_decl.param_count == 2);

    AstStmt *call_stmt = fn->as.func_decl.body->as.block.stmts[0];
    assert(call_stmt->kind == AST_STMT_EXPR);
    AstExpr *call = call_stmt->as.expr.expr;
    assert(call->kind == AST_EXPR_CALL);
    assert(call->as.call.callee->kind == AST_EXPR_IDENT);
    assert_token_text(call->as.call.callee->as.ident.name, "print");
    assert(call->as.call.arg_count == 1);
    assert(call->as.call.args[0]->kind == AST_EXPR_STRING);

    AstStmt *ret_stmt = fn->as.func_decl.body->as.block.stmts[1];
    assert(ret_stmt->kind == AST_STMT_RETURN);
    AstExpr *add = ret_stmt->as.ret.value;
    assert(add->kind == AST_EXPR_BINARY);
    assert(add->as.binary.op == TOKEN_PLUS);
    assert(add->as.binary.left->kind == AST_EXPR_UNARY);
    assert(add->as.binary.left->as.unary.op == TOKEN_MINUS);
    assert(add->as.binary.right->kind == AST_EXPR_BINARY);
    assert(add->as.binary.right->as.binary.op == TOKEN_STAR);

    ast_program_free(program);
}

static void test_syntax_errors(void) {
    const char *missing_semi = "x = 1\n";
    Lexer l1;
    lexer_init(&l1, missing_semi);
    Parser p1;
    parser_init(&p1, &l1);
    assert(parser_parse(&p1) == NULL);
    assert(p1.had_error);

    const char *ikwid_without_func = "ikwid mut x = 1;";
    Lexer l2;
    lexer_init(&l2, ikwid_without_func);
    Parser p2;
    parser_init(&p2, &l2);
    assert(parser_parse(&p2) == NULL);
    assert(p2.had_error);

    const char *if_without_brace = "if x > 0 return 1;";
    Lexer l3;
    lexer_init(&l3, if_without_brace);
    Parser p3;
    parser_init(&p3, &l3);
    assert(parser_parse(&p3) == NULL);
    assert(p3.had_error);
}

static void test_if_else(void) {
    const char *source =
        "if (a < b) {\n"
        "    return 1;\n"
        "} else if a == b {\n"
        "    return 0;\n"
        "} else {\n"
        "    return -1;\n"
        "}\n";

    Lexer lexer;
    lexer_init(&lexer, source);

    Parser parser;
    parser_init(&parser, &lexer);

    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);
    assert(!parser.had_error);
    assert(program->count == 1);

    AstStmt *s = program->stmts[0];
    assert(s->kind == AST_STMT_IF);
    assert(s->as.if_stmt.condition->kind == AST_EXPR_BINARY);
    assert(s->as.if_stmt.then_branch->kind == AST_STMT_BLOCK);
    assert(s->as.if_stmt.else_branch != NULL);
    assert(s->as.if_stmt.else_branch->kind == AST_STMT_IF);
    assert(s->as.if_stmt.else_branch->as.if_stmt.else_branch != NULL);
    assert(s->as.if_stmt.else_branch->as.if_stmt.else_branch->kind == AST_STMT_BLOCK);

    ast_program_free(program);
}

static void test_while_break_continue(void) {
    const char *source =
        "while i < 10 {\n"
        "    if i == 5 { break; }\n"
        "    continue;\n"
        "}\n";

    Lexer lexer;
    lexer_init(&lexer, source);

    Parser parser;
    parser_init(&parser, &lexer);

    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);
    assert(program->count == 1);

    AstStmt *loop = program->stmts[0];
    assert(loop->kind == AST_STMT_WHILE);
    assert(loop->as.while_stmt.condition->kind == AST_EXPR_BINARY);
    assert(loop->as.while_stmt.body->kind == AST_STMT_BLOCK);
    assert(loop->as.while_stmt.body->as.block.count == 2);

    AstStmt *inner_if = loop->as.while_stmt.body->as.block.stmts[0];
    assert(inner_if->as.if_stmt.then_branch->as.block.stmts[0]->kind == AST_STMT_BREAK);
    assert(loop->as.while_stmt.body->as.block.stmts[1]->kind == AST_STMT_CONTINUE);

    ast_program_free(program);

    const char *missing_semi = "while true { break }";
    Lexer l2;
    lexer_init(&l2, missing_semi);
    Parser p2;
    parser_init(&p2, &l2);
    assert(parser_parse(&p2) == NULL);
    assert(strcmp(p2.error_message, "expected ';' after break") == 0);
}

static void test_logical_precedence(void) {
    // || binds loosest, then &&, then ==, and ! binds tightest
    const char *source = "x = a || b && !c == d;";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    AstExpr *or_expr = program->stmts[0]->as.var_decl.value;
    assert(or_expr->kind == AST_EXPR_BINARY);
    assert(or_expr->as.binary.op == TOKEN_PIPE_PIPE);
    assert(or_expr->as.binary.left->kind == AST_EXPR_IDENT);

    AstExpr *and_expr = or_expr->as.binary.right;
    assert(and_expr->as.binary.op == TOKEN_AND_AND);

    AstExpr *eq = and_expr->as.binary.right;
    assert(eq->as.binary.op == TOKEN_EQUAL_EQUAL);
    assert(eq->as.binary.left->kind == AST_EXPR_UNARY);
    assert(eq->as.binary.left->as.unary.op == TOKEN_BANG);

    ast_program_free(program);
}

static void test_compound_assign(void) {
    const char *source = "x += 1 + 2; (y) = 3;";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);
    assert(program->count == 2);

    AstStmt *add = program->stmts[0];
    assert(add->kind == AST_STMT_ASSIGN);
    assert(add->as.assign.op == TOKEN_PLUS_EQUAL);
    assert(add->as.assign.target->kind == AST_EXPR_IDENT);
    assert(add->as.assign.value->kind == AST_EXPR_BINARY);

    AstStmt *plain = program->stmts[1];
    assert(plain->kind == AST_STMT_ASSIGN);
    assert(plain->as.assign.op == TOKEN_EQUAL);

    ast_program_free(program);

    Lexer l2;
    lexer_init(&l2, "x -= 1");
    Parser p2;
    parser_init(&p2, &l2);
    assert(parser_parse(&p2) == NULL);
    assert(strcmp(p2.error_message, "expected ';' after assignment") == 0);
}

static void test_conversions(void) {
    const char *source = "x = float(n + 1) * 2.0;";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    AstExpr *mul = program->stmts[0]->as.var_decl.value;
    assert(mul->kind == AST_EXPR_BINARY);
    assert(mul->as.binary.left->kind == AST_EXPR_CAST);
    assert(mul->as.binary.left->as.cast.target.type == TOKEN_TYPE_FLOAT);
    assert(mul->as.binary.left->as.cast.value->kind == AST_EXPR_BINARY);

    ast_program_free(program);

    Lexer l2;
    lexer_init(&l2, "x = int;");
    Parser p2;
    parser_init(&p2, &l2);
    assert(parser_parse(&p2) == NULL);
    assert(strcmp(p2.error_message, "expected '(' after type name in expression") == 0);
}

static void test_for_loop(void) {
    const char *source = "for i in 0..n + 1 { print(i); } for j in 1..=3 { }";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);
    assert(program->count == 2);

    AstStmt *loop = program->stmts[0];
    assert(loop->kind == AST_STMT_FOR);
    assert(!loop->as.for_stmt.inclusive);
    assert(loop->as.for_stmt.start->kind == AST_EXPR_INT);
    assert(loop->as.for_stmt.end->kind == AST_EXPR_BINARY);
    assert(loop->as.for_stmt.body->as.block.count == 1);
    assert(program->stmts[1]->as.for_stmt.inclusive);

    ast_program_free(program);

    // without a range it loops over the items of what follows in
    lexer_init(&lexer, "for c in word { }");
    parser_init(&parser, &lexer);
    program = parser_parse(&parser);
    assert(program != NULL && program->stmts[0]->as.for_stmt.end == NULL);
    ast_program_free(program);

    const char *bad[] = {"for in 0..1 { }", "for i 0..1 { }", "for i in 0..1 print(i);", "for i in v print(i);"};
    const char *messages[] = {
        "expected loop variable after 'for'",
        "expected 'in' after loop variable",
        "expected '{' after for header",
        "expected '{' after for header"
    };

    for (size_t i = 0; i < 4; i++) {
        Lexer l;
        lexer_init(&l, bad[i]);
        Parser p;
        parser_init(&p, &l);
        assert(parser_parse(&p) == NULL);
        assert(strcmp(p.error_message, messages[i]) == 0);
    }
}

// a variable always starts with a value, so reading one before it is set cannot happen
static void test_declarations_need_values(void) {
    const char *sources[] = {"x: int;", "mut x;", "mut x: int;", "func f() { y: str; }"};

    for (size_t i = 0; i < 4; i++) {
        Lexer lexer;
        lexer_init(&lexer, sources[i]);
        Parser parser;
        parser_init(&parser, &lexer);
        assert(parser_parse(&parser) == NULL);
        assert(strcmp(parser.error_message, "expected '=' in variable declaration") == 0);
    }
}

static void test_arrays(void) {
    const char *source = "x: [[int; 2]; 3] = [[1, 2], [0; 2], []]; y = f(1)[0][i + 1];";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    AstType *type = program->stmts[0]->as.var_decl.type;
    assert(type->kind == AST_TYPE_ARRAY);
    assert_token_text(type->length, "3");
    assert(type->elem->kind == AST_TYPE_ARRAY);
    assert(type->elem->elem->name.type == TOKEN_TYPE_INT);

    AstExpr *array = program->stmts[0]->as.var_decl.value;
    assert(array->kind == AST_EXPR_ARRAY && array->as.array.count == 3);
    assert(array->as.array.items[1]->as.array.is_repeat);
    assert_token_text(array->as.array.items[1]->as.array.repeat_count, "2");
    assert(array->as.array.items[2]->as.array.count == 0);

    // f(1)[0][i + 1] nests as index(index(call))
    AstExpr *outer = program->stmts[1]->as.var_decl.value;
    assert(outer->kind == AST_EXPR_INDEX);
    assert(outer->as.index.index->kind == AST_EXPR_BINARY);
    assert(outer->as.index.base->kind == AST_EXPR_INDEX);
    assert(outer->as.index.base->as.index.base->kind == AST_EXPR_CALL);
    ast_program_free(program);

    const char *bad[] = {"x: [int] = a;", "x: [int; n] = a;", "x = [1, 2;", "x = [1; n];", "x = a[1;"};
    const char *messages[] = {
        "expected ';' after array element type",
        "expected array length",
        "expected ']' after array items",
        "expected repeat count",
        "expected ']' after index"
    };

    for (size_t i = 0; i < 5; i++) {
        Lexer l;
        lexer_init(&l, bad[i]);
        Parser p;
        parser_init(&p, &l);
        assert(parser_parse(&p) == NULL);
        if (strcmp(p.error_message, messages[i]) != 0) {
            fprintf(stderr, "expected '%s', got '%s'\n", messages[i], p.error_message);
            assert(0);
        }
    }
}

static void test_slices(void) {
    const char *source = "func f(xs: []int) { } a = x[1..n]; b = x[..2]; c = x[3..]; d = x[..];";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    AstType *param = program->stmts[0]->as.func_decl.params[0].type;
    assert(param->kind == AST_TYPE_SLICE && param->elem->name.type == TOKEN_TYPE_INT);

    bool has_start[] = {true, false, true, false};
    bool has_end[] = {true, true, false, false};
    for (size_t i = 0; i < 4; i++) {
        AstExpr *slice = program->stmts[i + 1]->as.var_decl.value;
        assert(slice->kind == AST_EXPR_SLICE);
        assert(slice->as.slice.base->kind == AST_EXPR_IDENT);
        assert((slice->as.slice.start != NULL) == has_start[i]);
        assert((slice->as.slice.end != NULL) == has_end[i]);
    }
    ast_program_free(program);

    Lexer l;
    lexer_init(&l, "a = x[1..2;");
    Parser p;
    parser_init(&p, &l);
    assert(parser_parse(&p) == NULL);
    assert(strcmp(p.error_message, "expected ']' after slice range") == 0);
}

static void test_structs(void) {
    const char *source =
        "struct P { x: int, tags: []str, }\n"
        "struct E {}\n"
        "p = P { x: 1, tags: t };\n"
        "q = ps[0].pos.x;\n"
        "if ok { p.x = 2; }\n"
        "while f(P { x: 1 }) { }\n";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    if (!program)
        fprintf(stderr, "%s\n", parser.error_message);
    assert(program != NULL);
    assert(program->count == 6);

    AstStmt *decl = program->stmts[0];
    assert(decl->kind == AST_STMT_STRUCT_DECL && decl->as.struct_decl.count == 2);
    assert_token_text(decl->as.struct_decl.fields[1].name, "tags");
    assert(decl->as.struct_decl.fields[1].type->kind == AST_TYPE_SLICE);
    assert(program->stmts[1]->as.struct_decl.count == 0);

    AstExpr *literal = program->stmts[2]->as.var_decl.value;
    assert(literal->kind == AST_EXPR_STRUCT && literal->as.struct_lit.count == 2);
    assert_token_text(literal->as.struct_lit.fields[1].name, "tags");

    AstExpr *field = program->stmts[3]->as.var_decl.value;
    assert(field->kind == AST_EXPR_FIELD);
    assert_token_text(field->as.field.name, "x");
    assert(field->as.field.base->kind == AST_EXPR_FIELD);
    assert(field->as.field.base->as.field.base->kind == AST_EXPR_INDEX);

    // `ok {` in a header opens the body, inside call parens a literal is fine again
    AstStmt *branch = program->stmts[4];
    assert(branch->as.if_stmt.condition->kind == AST_EXPR_IDENT);
    assert(branch->as.if_stmt.then_branch->as.block.stmts[0]->kind == AST_STMT_ASSIGN);
    assert(program->stmts[5]->as.while_stmt.condition->as.call.args[0]->kind == AST_EXPR_STRUCT);
    ast_program_free(program);

    const char *bad[] = {"struct { }", "struct P x: int }", "struct P { x int }", "struct P { x: int y: int }",
                         "p = P { x 1 };", "p = a.1;"};
    const char *messages[] = {
        "expected struct name",
        "expected '{' after struct name",
        "expected ':' after field name",
        "expected '}' after struct fields",
        "expected ':' after field name",
        "expected field name after '.'"
    };

    for (size_t i = 0; i < 6; i++) {
        Lexer l;
        lexer_init(&l, bad[i]);
        Parser p;
        parser_init(&p, &l);
        assert(parser_parse(&p) == NULL);
        if (strcmp(p.error_message, messages[i]) != 0) {
            fprintf(stderr, "expected '%s', got '%s'\n", messages[i], p.error_message);
            assert(0);
        }
    }
}

static void test_impl(void) {
    const char *source = "impl P { func a(self) { } func b(mut self, x: int) -> int { return x; } func c() { } }";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    AstStmt *impl = program->stmts[0];
    assert(impl->kind == AST_STMT_IMPL && impl->as.impl.count == 3);
    assert_token_text(impl->as.impl.name, "P");

    AstStmt *a = impl->as.impl.methods[0];
    AstStmt *b = impl->as.impl.methods[1];
    AstStmt *c = impl->as.impl.methods[2];
    assert(a->as.func_decl.has_self && !a->as.func_decl.self_mutable && a->as.func_decl.param_count == 0);
    assert(b->as.func_decl.has_self && b->as.func_decl.self_mutable && b->as.func_decl.param_count == 1);
    assert(!c->as.func_decl.has_self);
    ast_program_free(program);

    // self is only special as the first parameter of a method
    const char *bad[] = {"impl { }", "impl P func a() { } }", "impl P { x = 1; }", "impl P { func a(self x) { } }",
                         "func f(self) { }"};
    const char *messages[] = {
        "expected type name after 'impl'",
        "expected '{' after impl name",
        "expected 'func' in impl block",
        "expected ',' or ')' after self",
        "expected ':' after parameter name"
    };

    for (size_t i = 0; i < 5; i++) {
        Lexer l;
        lexer_init(&l, bad[i]);
        Parser p;
        parser_init(&p, &l);
        assert(parser_parse(&p) == NULL);
        if (strcmp(p.error_message, messages[i]) != 0) {
            fprintf(stderr, "expected '%s', got '%s'\n", messages[i], p.error_message);
            assert(0);
        }
    }
}

static void test_enums(void) {
    const char *source =
        "enum E { A, B(int), C(str, []int), }\n"
        "match e { E.A => { } E.C(s, _) => { x = 1; }, _ => { } }\n";

    Lexer lexer;
    lexer_init(&lexer, source);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    AstStmt *decl = program->stmts[0];
    assert(decl->kind == AST_STMT_ENUM_DECL && decl->as.enum_decl.count == 3);
    assert(decl->as.enum_decl.variants[0].count == 0);
    assert(decl->as.enum_decl.variants[2].count == 2);
    assert(decl->as.enum_decl.variants[2].types[1]->kind == AST_TYPE_SLICE);

    AstStmt *m = program->stmts[1];
    assert(m->kind == AST_STMT_MATCH && m->as.match.count == 3);
    assert(m->as.match.value->kind == AST_EXPR_IDENT);
    assert_token_text(m->as.match.arms[0].variant, "A");
    assert(m->as.match.arms[0].binding_count == 0);
    assert(m->as.match.arms[1].binding_count == 2);
    assert_token_text(m->as.match.arms[1].bindings[1], "_");
    assert(m->as.match.arms[1].body->as.block.count == 1);
    assert(m->as.match.arms[2].is_wildcard);
    ast_program_free(program);

    const char *bad[] = {"enum { }", "enum E { A(int }", "enum E { 1 }", "match e { E. => { } }", "match e { E.A { } }",
                         "match e { E.A => x; }", "match e { E.A(1) => { } }"};
    const char *messages[] = {
        "expected enum name",
        "expected ')' after variant types",
        "expected variant name",
        "expected variant name",
        "expected '=>' after pattern",
        "expected '{' after '=>'",
        "expected a name to bind"
    };

    for (size_t i = 0; i < 7; i++) {
        Lexer l;
        lexer_init(&l, bad[i]);
        Parser p;
        parser_init(&p, &l);
        assert(parser_parse(&p) == NULL);
        if (strcmp(p.error_message, messages[i]) != 0) {
            fprintf(stderr, "expected '%s', got '%s'\n", messages[i], p.error_message);
            assert(0);
        }
    }
}

static void test_generic_types(void) {
    Lexer lexer;
    lexer_init(&lexer, "x: Result[Option[int], [str; 2]] = y; match x { Ok(v) => { } Err(_) => { } }");
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    AstType *type = program->stmts[0]->as.var_decl.type;
    assert(type->kind == AST_TYPE_GENERIC && type->arg_count == 2);
    assert_token_text(type->name, "Result");
    assert(type->args[0]->kind == AST_TYPE_GENERIC && type->args[0]->arg_count == 1);
    assert(type->args[1]->kind == AST_TYPE_ARRAY);

    AstMatchArm *arm = &program->stmts[1]->as.match.arms[0];
    assert(!arm->has_enum_name && !arm->is_wildcard);
    assert_token_text(arm->variant, "Ok");
    ast_program_free(program);

    Lexer l;
    lexer_init(&l, "x: Option[int = y;");
    Parser p;
    parser_init(&p, &l);
    assert(parser_parse(&p) == NULL);
    assert(strcmp(p.error_message, "expected ']' after type arguments") == 0);
}

static void test_deref(void) {
    Lexer lexer;
    lexer_init(&lexer, "*b = **c + 1;");
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    AstStmt *assign = program->stmts[0];
    assert(assign->kind == AST_STMT_ASSIGN && assign->as.assign.target->kind == AST_EXPR_DEREF);
    AstExpr *sum = assign->as.assign.value;
    assert(sum->kind == AST_EXPR_BINARY && sum->as.binary.left->kind == AST_EXPR_DEREF);
    assert(sum->as.binary.left->as.deref.operand->kind == AST_EXPR_DEREF);
    ast_program_free(program);
}

static void test_refs(void) {
    Lexer lexer;
    lexer_init(&lexer, "func f(a: &int, b: &mut [int; 2]) { g(&x, &mut y.z); }");
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    AstStmt *func = program->stmts[0];
    assert(func->as.func_decl.params[0].type->kind == AST_TYPE_REF && !func->as.func_decl.params[0].type->is_mut);
    AstType *second = func->as.func_decl.params[1].type;
    assert(second->kind == AST_TYPE_REF && second->is_mut && second->elem->kind == AST_TYPE_ARRAY);

    AstExpr *call = func->as.func_decl.body->as.block.stmts[0]->as.expr.expr;
    assert(call->as.call.args[0]->kind == AST_EXPR_REF && !call->as.call.args[0]->as.ref.is_mut);
    assert(call->as.call.args[1]->as.ref.is_mut && call->as.call.args[1]->as.ref.operand->kind == AST_EXPR_FIELD);
    ast_program_free(program);

    // a reference type anywhere but a parameter does not parse
    Lexer kept;
    lexer_init(&kept, "x: &int = 1;");
    Parser kept_parser;
    parser_init(&kept_parser, &kept);
    assert(parser_parse(&kept_parser) == NULL);
}

static void test_defer_stmt(void) {
    Lexer lexer;
    lexer_init(&lexer, "defer print(1); defer { x = 1; }");
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL && program->count == 2);
    assert(program->stmts[0]->kind == AST_STMT_DEFER && program->stmts[0]->as.defer.body->kind == AST_STMT_EXPR);
    assert(program->stmts[1]->as.defer.body->kind == AST_STMT_BLOCK);
    ast_program_free(program);
}

static void test_imports(void) {
    Lexer lexer;
    lexer_init(&lexer, "import a.b; pub func f() {} pub struct S { x: int } func g(p: b.S) { s = b.S { x: 1 }; match e { b.E.A => {} } }");
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL && program->count == 4);
    assert(program->stmts[0]->kind == AST_STMT_IMPORT && program->stmts[0]->as.import.count == 2);
    assert(program->stmts[1]->as.func_decl.is_pub && program->stmts[2]->as.struct_decl.is_pub);
    AstStmt *g = program->stmts[3];
    assert(!g->as.func_decl.is_pub && g->as.func_decl.params[0].type->has_module);
    AstStmt **body = g->as.func_decl.body->as.block.stmts;
    assert(body[0]->as.var_decl.value->kind == AST_EXPR_STRUCT && body[0]->as.var_decl.value->as.struct_lit.has_module);
    assert(body[1]->as.match.arms[0].has_module);
    ast_program_free(program);

    lexer_init(&lexer, "extern func puts(s: str) -> i32; pub extern func getenv(n: str) -> *u8;");
    parser_init(&parser, &lexer);
    program = parser_parse(&parser);
    assert(program != NULL && program->count == 2);
    assert(program->stmts[0]->as.func_decl.is_extern && program->stmts[0]->as.func_decl.body == NULL);
    assert(program->stmts[1]->as.func_decl.is_pub && program->stmts[1]->as.func_decl.return_type->kind == AST_TYPE_PTR);
    ast_program_free(program);

    lexer_init(&lexer, "pub impl S {}");
    parser_init(&parser, &lexer);
    assert(parser_parse(&parser) == NULL);
    assert(strcmp(parser.error_message, "only functions, structs, enums and variables can be pub") == 0);
}

static void test_type_params(void) {
    Lexer lexer;
    lexer_init(&lexer, "func id[T](x: T) -> T { return x; } struct P[A, B] { a: A } enum E[T] { X(T) } impl P[A, B] {}");
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    assert(program != NULL && program->count == 4);
    assert(program->stmts[0]->as.func_decl.type_param_count == 1);
    assert(program->stmts[1]->as.struct_decl.type_param_count == 2);
    assert(program->stmts[2]->as.enum_decl.type_param_count == 1);
    assert(program->stmts[3]->as.impl.type_param_count == 2);

    // a copy owns everything it points at, freeing both must not double free
    AstStmt *copy = ast_stmt_clone(program->stmts[0]);
    assert(copy && copy != program->stmts[0] && copy->as.func_decl.body != program->stmts[0]->as.func_decl.body);
    assert(copy->as.func_decl.type_params != program->stmts[0]->as.func_decl.type_params);
    ast_stmt_free(copy);
    ast_program_free(program);

    lexer_init(&lexer, "func f[]() {}");
    parser_init(&parser, &lexer);
    assert(parser_parse(&parser) == NULL);
}

static void test_ast_print(void) {
    const char *source =
        "mut x: int = 1 + 2;\n"
        "ikwid func print(msg: str) -> int {\n"
        "    print(-x);\n"
        "    return;\n"
        "}\n";

    const char *expected =
        "mut x: int\n"
        "  binary PLUS\n"
        "    literal 1\n"
        "    literal 2\n"
        "ikwid func print(msg: str) -> int\n"
        "  block\n"
        "    expr\n"
        "      call\n"
        "        ident print\n"
        "        unary MINUS\n"
        "          ident x\n"
        "    return\n";

    Lexer lexer;
    lexer_init(&lexer, source);

    Parser parser;
    parser_init(&parser, &lexer);

    AstProgram *program = parser_parse(&parser);
    assert(program != NULL);

    FILE *out = tmpfile();
    assert(out != NULL);
    ast_program_print(out, program);

    char buffer[512];
    rewind(out);
    size_t read = fread(buffer, 1, sizeof(buffer) - 1, out);
    buffer[read] = '\0';
    fclose(out);

    assert(strcmp(buffer, expected) == 0);

    ast_program_free(program);
}

int main(void) {
    test_basic_program();
    test_function_expressions_and_precedence();
    test_syntax_errors();
    test_if_else();
    test_while_break_continue();
    test_logical_precedence();
    test_compound_assign();
    test_conversions();
    test_for_loop();
    test_declarations_need_values();
    test_arrays();
    test_slices();
    test_structs();
    test_impl();
    test_enums();
    test_generic_types();
    test_deref();
    test_refs();
    test_defer_stmt();
    test_type_params();
    test_imports();
    test_ast_print();

    printf("parser tests passed\n");
    return 0;
}
