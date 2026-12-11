#include <nili/parser.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_error(Parser *parser, Token token, const char *message) {
    if (parser->had_error)
        return;

    parser->had_error = true;
    parser->error_line = token.line;
    parser->error_column = token.column;
    snprintf(parser->error_message, sizeof(parser->error_message), "%s", message);
}

static void advance_token(Parser *parser) {
    parser->previous = parser->current;
    parser->current = parser->next;
    parser->next = lexer_next(parser->lexer);

    if (parser->current.type == TOKEN_ERROR)
        set_error(parser, parser->current, "invalid token");
}

static bool check(Parser *parser, TokenType type) {
    return parser->current.type == type;
}

static bool match(Parser *parser, TokenType type) {
    if (!check(parser, type))
        return false;

    advance_token(parser);
    return true;
}

static bool consume(Parser *parser, TokenType type, const char *message) {
    if (check(parser, type)) {
        advance_token(parser);
        return true;
    }

    set_error(parser, parser->current, message);
    return false;
}

static bool is_type_token(TokenType type) {
    switch (type) {
        case TOKEN_TYPE_INT:
        case TOKEN_TYPE_UINT:
        case TOKEN_TYPE_FLOAT:
        case TOKEN_TYPE_STR:
        case TOKEN_TYPE_BOOL:
        case TOKEN_TYPE_CHAR:
        case TOKEN_IDENTIFIER:
        case TOKEN_LEFT_BRACKET:
            return true;
        default:
            return false;
    }
}

static void *grow_array(void *ptr, size_t elem_size, size_t *capacity) {
    size_t new_cap = (*capacity == 0) ? 4 : (*capacity * 2);
    void *new_ptr = realloc(ptr, new_cap * elem_size);
    if (!new_ptr)
        return NULL;

    *capacity = new_cap;
    return new_ptr;
}

static AstType *parse_type(Parser *parser);

// the [arg, ...] of a generic type, after the opening bracket
static bool parse_type_args(Parser *parser, AstType *type) {
    size_t capacity = 0;
    do {
        AstType *arg = parse_type(parser);
        if (!arg)
            return false;

        if (type->arg_count == capacity) {
            AstType **grown = grow_array(type->args, sizeof(AstType *), &capacity);
            if (!grown) {
                set_error(parser, type->name, "out of memory");
                ast_type_free(arg);
                return false;
            }
            type->args = grown;
        }
        type->args[type->arg_count++] = arg;
    } while (match(parser, TOKEN_COMMA));

    return consume(parser, TOKEN_RIGHT_BRACKET, "expected ']' after type arguments");
}

static AstType *parse_type(Parser *parser) {
    // *T is a raw pointer, it only means something to c
    if (match(parser, TOKEN_STAR)) {
        Token star = parser->previous;
        AstType *elem = parse_type(parser);
        AstType *type = elem ? calloc(1, sizeof(AstType)) : NULL;
        if (!type) {
            if (elem)
                set_error(parser, star, "out of memory");
            ast_type_free(elem);
            return NULL;
        }
        *type = (AstType){.kind = AST_TYPE_PTR, .name = star, .elem = elem};
        return type;
    }

    if (!is_type_token(parser->current.type)) {
        set_error(parser, parser->current, "expected type name");
        return NULL;
    }

    AstType *type = calloc(1, sizeof(AstType));
    if (!type) {
        set_error(parser, parser->current, "out of memory");
        return NULL;
    }

    type->name = parser->current;
    advance_token(parser);

    // module.Name
    if (type->name.type == TOKEN_IDENTIFIER && match(parser, TOKEN_DOT)) {
        if (!consume(parser, TOKEN_IDENTIFIER, "expected type name after '.'")) {
            ast_type_free(type);
            return NULL;
        }
        type->has_module = true;
        type->module = type->name;
        type->name = parser->previous;
    }

    if (type->name.type == TOKEN_IDENTIFIER && match(parser, TOKEN_LEFT_BRACKET)) {
        type->kind = AST_TYPE_GENERIC;
        if (!parse_type_args(parser, type)) {
            ast_type_free(type);
            return NULL;
        }
        return type;
    }

    if (type->name.type != TOKEN_LEFT_BRACKET) {
        type->kind = AST_TYPE_NAME;
        return type;
    }

    // []elem
    if (match(parser, TOKEN_RIGHT_BRACKET)) {
        type->kind = AST_TYPE_SLICE;
        if (!(type->elem = parse_type(parser))) {
            ast_type_free(type);
            return NULL;
        }
        return type;
    }

    // [elem; length]
    type->kind = AST_TYPE_ARRAY;
    bool ok = (type->elem = parse_type(parser)) != NULL &&
              consume(parser, TOKEN_SEMICOLON, "expected ';' after array element type") &&
              consume(parser, TOKEN_INTEGER, "expected array length");
    if (ok) {
        type->length = parser->previous;
        ok = consume(parser, TOKEN_RIGHT_BRACKET, "expected ']' after array length");
    }

    if (!ok) {
        ast_type_free(type);
        return NULL;
    }
    return type;
}

static void free_params(AstParam *params, size_t count) {
    for (size_t i = 0; i < count; i++)
        ast_type_free(params[i].type);
    free(params);
}

static AstExpr *alloc_expr(Parser *parser, AstExprKind kind, Token token) {
    AstExpr *expr = calloc(1, sizeof(AstExpr));
    if (!expr) {
        set_error(parser, token, "out of memory");
        return NULL;
    }

    expr->kind = kind;
    expr->line = token.line;
    expr->column = token.column;
    return expr;
}

static AstStmt *alloc_stmt(Parser *parser, AstStmtKind kind, Token token) {
    AstStmt *stmt = calloc(1, sizeof(AstStmt));
    if (!stmt) {
        set_error(parser, token, "out of memory");
        return NULL;
    }

    stmt->kind = kind;
    stmt->line = token.line;
    stmt->column = token.column;
    return stmt;
}

static AstExpr *parse_expression(Parser *parser);
static AstStmt *parse_statement(Parser *parser);

// brackets end any ambiguity with a body, so struct literals are fine again inside them
static AstExpr *parse_nested(Parser *parser) {
    bool saved = parser->no_struct_literal;
    parser->no_struct_literal = false;
    AstExpr *expr = parse_expression(parser);
    parser->no_struct_literal = saved;
    return expr;
}

// an if, while or for header, where `name {` starts the body and not a struct literal
static AstExpr *parse_header(Parser *parser) {
    bool saved = parser->no_struct_literal;
    parser->no_struct_literal = true;
    AstExpr *expr = parse_expression(parser);
    parser->no_struct_literal = saved;
    return expr;
}

// `name:` in struct declarations and literals
static bool parse_field_name(Parser *parser, Token *out) {
    if (!consume(parser, TOKEN_IDENTIFIER, "expected field name"))
        return false;
    *out = parser->previous;
    return consume(parser, TOKEN_COLON, "expected ':' after field name");
}

static void free_field_inits(AstFieldInit *fields, size_t count) {
    for (size_t i = 0; i < count; i++)
        ast_expr_free(fields[i].value);
    free(fields);
}

// the name is already read and the current token is the '{'
static AstExpr *parse_struct_literal(Parser *parser, const Token *module, Token name) {
    advance_token(parser);

    AstFieldInit *fields = NULL;
    size_t count = 0;
    size_t capacity = 0;

    while (!check(parser, TOKEN_RIGHT_BRACE)) {
        AstFieldInit field = {0};
        if (!parse_field_name(parser, &field.name) || !(field.value = parse_nested(parser)))
            goto fail;

        if (count == capacity) {
            AstFieldInit *grown = grow_array(fields, sizeof(AstFieldInit), &capacity);
            if (!grown) {
                set_error(parser, field.name, "out of memory");
                ast_expr_free(field.value);
                goto fail;
            }
            fields = grown;
        }
        fields[count++] = field;

        if (!match(parser, TOKEN_COMMA))
            break;
    }

    AstExpr *expr = NULL;
    if (!consume(parser, TOKEN_RIGHT_BRACE, "expected '}' after struct fields") ||
        !(expr = alloc_expr(parser, AST_EXPR_STRUCT, name)))
        goto fail;

    expr->as.struct_lit.name = name;
    expr->as.struct_lit.has_module = module != NULL;
    if (module)
        expr->as.struct_lit.module = *module;
    expr->as.struct_lit.fields = fields;
    expr->as.struct_lit.count = count;
    return expr;

fail:
    free_field_inits(fields, count);
    return NULL;
}

static void free_exprs(AstExpr **items, size_t count) {
    for (size_t i = 0; i < count; i++)
        ast_expr_free(items[i]);
    free(items);
}

// reads `a, b, c` up to and including the closing token, the first item may already be parsed
static bool parse_expr_list(Parser *parser, AstExpr *first, TokenType closing, const char *message,
                            AstExpr ***out_items, size_t *out_count) {
    AstExpr **items = NULL;
    size_t count = 0;
    size_t capacity = 0;
    AstExpr *item = first;

    if (item || !check(parser, closing)) {
        do {
            if (!item && !(item = parse_nested(parser)))
                goto fail;

            if (count == capacity) {
                AstExpr **grown = grow_array(items, sizeof(AstExpr *), &capacity);
                if (!grown) {
                    set_error(parser, parser->current, "out of memory");
                    ast_expr_free(item);
                    goto fail;
                }
                items = grown;
            }

            items[count++] = item;
            item = NULL;
        } while (match(parser, TOKEN_COMMA));
    }

    if (!consume(parser, closing, message))
        goto fail;

    *out_items = items;
    *out_count = count;
    return true;

fail:
    free_exprs(items, count);
    return false;
}

static AstExpr *parse_array(Parser *parser, Token bracket) {
    AstExpr *expr = alloc_expr(parser, AST_EXPR_ARRAY, bracket);
    if (!expr)
        return NULL;

    if (check(parser, TOKEN_RIGHT_BRACKET)) {
        advance_token(parser);
        return expr;
    }

    AstExpr *first = parse_nested(parser);
    if (!first) {
        ast_expr_free(expr);
        return NULL;
    }

    // [value; count]
    if (match(parser, TOKEN_SEMICOLON)) {
        expr->as.array.is_repeat = true;
        expr->as.array.items = malloc(sizeof(AstExpr *));
        if (!expr->as.array.items) {
            set_error(parser, bracket, "out of memory");
            ast_expr_free(first);
            ast_expr_free(expr);
            return NULL;
        }
        expr->as.array.items[0] = first;
        expr->as.array.count = 1;

        if (!consume(parser, TOKEN_INTEGER, "expected repeat count")) {
            ast_expr_free(expr);
            return NULL;
        }
        expr->as.array.repeat_count = parser->previous;

        if (!consume(parser, TOKEN_RIGHT_BRACKET, "expected ']' after repeat count")) {
            ast_expr_free(expr);
            return NULL;
        }
        return expr;
    }

    if (!parse_expr_list(parser, first, TOKEN_RIGHT_BRACKET, "expected ']' after array items",
                         &expr->as.array.items, &expr->as.array.count)) {
        ast_expr_free(expr);
        return NULL;
    }
    return expr;
}

static AstExpr *parse_primary(Parser *parser) {
    Token token = parser->current;

    if (match(parser, TOKEN_INTEGER)) {
        AstExpr *expr = alloc_expr(parser, AST_EXPR_INT, token);
        if (expr)
            expr->as.literal.token = token;
        return expr;
    }

    if (match(parser, TOKEN_FLOAT)) {
        AstExpr *expr = alloc_expr(parser, AST_EXPR_FLOAT, token);
        if (expr)
            expr->as.literal.token = token;
        return expr;
    }

    if (match(parser, TOKEN_STRING)) {
        AstExpr *expr = alloc_expr(parser, AST_EXPR_STRING, token);
        if (expr)
            expr->as.literal.token = token;
        return expr;
    }

    if (match(parser, TOKEN_CHAR)) {
        AstExpr *expr = alloc_expr(parser, AST_EXPR_CHAR, token);
        if (expr)
            expr->as.literal.token = token;
        return expr;
    }

    if (match(parser, TOKEN_KW_TRUE) || match(parser, TOKEN_KW_FALSE)) {
        AstExpr *expr = alloc_expr(parser, AST_EXPR_BOOL, token);
        if (expr)
            expr->as.literal.token = token;
        return expr;
    }

    if (check(parser, TOKEN_IDENTIFIER) && parser->next.type == TOKEN_LEFT_BRACE && !parser->no_struct_literal) {
        advance_token(parser);
        return parse_struct_literal(parser, NULL, token);
    }

    // size_of(T) and align_of(T) take a type where a call would take values
    bool is_size = token.type == TOKEN_IDENTIFIER && parser->next.type == TOKEN_LEFT_PAREN &&
                   ((token.length == 7 && memcmp(token.start, "size_of", 7) == 0) ||
                    (token.length == 8 && memcmp(token.start, "align_of", 8) == 0));
    if (is_size) {
        advance_token(parser);
        advance_token(parser);
        AstType *type = parse_type(parser);
        if (!type || !consume(parser, TOKEN_RIGHT_PAREN, "expected ')' after the type")) {
            ast_type_free(type);
            return NULL;
        }
        AstExpr *expr = alloc_expr(parser, AST_EXPR_SIZE_OF, token);
        if (!expr) {
            ast_type_free(type);
            return NULL;
        }
        expr->as.size_of.name = token;
        expr->as.size_of.type = type;
        return expr;
    }

    if (match(parser, TOKEN_IDENTIFIER)) {
        AstExpr *expr = alloc_expr(parser, AST_EXPR_IDENT, token);
        if (expr)
            expr->as.ident.name = token;
        return expr;
    }

    // a type name used like a call converts its argument, e.g. float(n)
    if (token.type == TOKEN_TYPE_INT || token.type == TOKEN_TYPE_UINT || token.type == TOKEN_TYPE_FLOAT ||
        token.type == TOKEN_TYPE_CHAR || token.type == TOKEN_TYPE_BOOL || token.type == TOKEN_TYPE_STR) {
        advance_token(parser);
        if (!consume(parser, TOKEN_LEFT_PAREN, "expected '(' after type name in expression"))
            return NULL;

        AstExpr *value = parse_expression(parser);
        if (!value)
            return NULL;

        if (!consume(parser, TOKEN_RIGHT_PAREN, "expected ')' after conversion")) {
            ast_expr_free(value);
            return NULL;
        }

        AstExpr *expr = alloc_expr(parser, AST_EXPR_CAST, token);
        if (!expr) {
            ast_expr_free(value);
            return NULL;
        }

        expr->as.cast.target = token;
        expr->as.cast.value = value;
        return expr;
    }

    if (match(parser, TOKEN_LEFT_BRACKET))
        return parse_array(parser, token);

    if (match(parser, TOKEN_LEFT_PAREN)) {
        AstExpr *inner = parse_nested(parser);
        if (!inner)
            return NULL;

        if (!consume(parser, TOKEN_RIGHT_PAREN, "expected ')' after expression")) {
            ast_expr_free(inner);
            return NULL;
        }
        return inner;
    }

    set_error(parser, token, "expected expression");
    return NULL;
}

// base[index] or base[start..end] with optional ends, takes ownership of base
static AstExpr *parse_index(Parser *parser, AstExpr *base, Token bracket) {
    AstExpr *start = NULL;
    AstExpr *end = NULL;
    bool is_slice = false;
    AstExpr *expr = NULL;

    bool ok = check(parser, TOKEN_DOT_DOT) || (start = parse_nested(parser)) != NULL;
    if (ok && match(parser, TOKEN_DOT_DOT)) {
        is_slice = true;
        if (!check(parser, TOKEN_RIGHT_BRACKET))
            ok = (end = parse_nested(parser)) != NULL;
    }

    ok = ok && consume(parser, TOKEN_RIGHT_BRACKET, is_slice ? "expected ']' after slice range" : "expected ']' after index") &&
         (expr = alloc_expr(parser, is_slice ? AST_EXPR_SLICE : AST_EXPR_INDEX, bracket)) != NULL;
    if (!ok) {
        ast_expr_free(base);
        ast_expr_free(start);
        ast_expr_free(end);
        return NULL;
    }

    if (is_slice) {
        expr->as.slice.base = base;
        expr->as.slice.start = start;
        expr->as.slice.end = end;
    } else {
        expr->as.index.base = base;
        expr->as.index.index = start;
    }
    return expr;
}

// calls, indexing and ? bind tightest and chain left to right, like f(x)[0]?(y)
static AstExpr *parse_call(Parser *parser) {
    AstExpr *expr = parse_primary(parser);

    while (expr) {
        Token token = parser->current;
        AstExpr *outer;

        if (match(parser, TOKEN_LEFT_PAREN)) {
            AstExpr **args;
            size_t count;
            if (!parse_expr_list(parser, NULL, TOKEN_RIGHT_PAREN, "expected ')' after arguments", &args, &count)) {
                ast_expr_free(expr);
                return NULL;
            }

            if (!(outer = alloc_expr(parser, AST_EXPR_CALL, token))) {
                free_exprs(args, count);
                ast_expr_free(expr);
                return NULL;
            }
            outer->as.call.callee = expr;
            outer->as.call.args = args;
            outer->as.call.arg_count = count;
        } else if (match(parser, TOKEN_LEFT_BRACKET)) {
            if (!(outer = parse_index(parser, expr, token)))
                return NULL;
        } else if (match(parser, TOKEN_QUESTION)) {
            if (!(outer = alloc_expr(parser, AST_EXPR_UNARY, token))) {
                ast_expr_free(expr);
                return NULL;
            }
            outer->as.unary.op = TOKEN_QUESTION;
            outer->as.unary.operand = expr;
        } else if (match(parser, TOKEN_DOT)) {
            if (!consume(parser, TOKEN_IDENTIFIER, "expected field name after '.'") ||
                !(outer = alloc_expr(parser, AST_EXPR_FIELD, token))) {
                ast_expr_free(expr);
                return NULL;
            }
            outer->as.field.base = expr;
            outer->as.field.name = parser->previous;

            // module.Name { ... } is a struct literal from an imported file
            if (expr->kind == AST_EXPR_IDENT && check(parser, TOKEN_LEFT_BRACE) && !parser->no_struct_literal) {
                Token module = expr->as.ident.name;
                Token name = outer->as.field.name;
                ast_expr_free(outer);
                outer = parse_struct_literal(parser, &module, name);
                if (!outer)
                    return NULL;
            }
        } else {
            break;
        }

        expr = outer;
    }

    return expr;
}

static AstExpr *parse_unary(Parser *parser) {
    if (match(parser, TOKEN_STAR)) {
        Token star = parser->previous;
        AstExpr *operand = parse_unary(parser);
        AstExpr *expr = operand ? alloc_expr(parser, AST_EXPR_DEREF, star) : NULL;
        if (!expr) {
            ast_expr_free(operand);
            return NULL;
        }
        expr->as.deref.operand = operand;
        return expr;
    }

    if (match(parser, TOKEN_AMP)) {
        Token amp = parser->previous;
        bool is_mut = match(parser, TOKEN_KW_MUT);
        AstExpr *operand = parse_unary(parser);
        AstExpr *expr = operand ? alloc_expr(parser, AST_EXPR_REF, amp) : NULL;
        if (!expr) {
            ast_expr_free(operand);
            return NULL;
        }
        expr->as.ref.operand = operand;
        expr->as.ref.is_mut = is_mut;
        return expr;
    }

    if (match(parser, TOKEN_MINUS) || match(parser, TOKEN_BANG)) {
        Token op = parser->previous;
        AstExpr *operand = parse_unary(parser);
        if (!operand)
            return NULL;

        AstExpr *expr = alloc_expr(parser, AST_EXPR_UNARY, op);
        if (!expr) {
            ast_expr_free(operand);
            return NULL;
        }

        expr->as.unary.op = op.type;
        expr->as.unary.operand = operand;
        return expr;
    }

    return parse_call(parser);
}

static AstExpr *parse_binary(
    Parser *parser,
    AstExpr *(*sub_parse)(Parser *),
    const TokenType *ops,
    size_t op_count
) {
    AstExpr *left = sub_parse(parser);
    if (!left)
        return NULL;

    for (;;) {
        bool matched = false;
        for (size_t i = 0; i < op_count; i++) {
            if (match(parser, ops[i])) {
                matched = true;
                break;
            }
        }
        if (!matched)
            break;

        Token op = parser->previous;
        AstExpr *right = sub_parse(parser);
        if (!right) {
            ast_expr_free(left);
            return NULL;
        }

        AstExpr *bin = alloc_expr(parser, AST_EXPR_BINARY, op);
        if (!bin) {
            ast_expr_free(left);
            ast_expr_free(right);
            return NULL;
        }

        bin->as.binary.op = op.type;
        bin->as.binary.left = left;
        bin->as.binary.right = right;
        left = bin;
    }

    return left;
}

static AstExpr *parse_factor(Parser *parser) {
    static const TokenType ops[] = {TOKEN_STAR, TOKEN_SLASH, TOKEN_PERCENT};
    return parse_binary(parser, parse_unary, ops, sizeof(ops) / sizeof(ops[0]));
}

static AstExpr *parse_term(Parser *parser) {
    static const TokenType ops[] = {TOKEN_PLUS, TOKEN_MINUS};
    return parse_binary(parser, parse_factor, ops, sizeof(ops) / sizeof(ops[0]));
}

static AstExpr *parse_shift(Parser *parser) {
    static const TokenType ops[] = {TOKEN_LESS_LESS, TOKEN_GREATER_GREATER};
    return parse_binary(parser, parse_term, ops, sizeof(ops) / sizeof(ops[0]));
}

static AstExpr *parse_bit_and(Parser *parser) {
    static const TokenType ops[] = {TOKEN_AMP};
    return parse_binary(parser, parse_shift, ops, 1);
}

static AstExpr *parse_bit_xor(Parser *parser) {
    static const TokenType ops[] = {TOKEN_CARET};
    return parse_binary(parser, parse_bit_and, ops, 1);
}

// bit operators bind tighter than comparisons, so `flags & MASK == 0` tests the masked bits
static AstExpr *parse_bit_or(Parser *parser) {
    static const TokenType ops[] = {TOKEN_PIPE};
    return parse_binary(parser, parse_bit_xor, ops, 1);
}

static AstExpr *parse_comparison(Parser *parser) {
    static const TokenType ops[] = {
        TOKEN_LESS, TOKEN_LESS_EQUAL, TOKEN_GREATER, TOKEN_GREATER_EQUAL
    };
    return parse_binary(parser, parse_bit_or, ops, sizeof(ops) / sizeof(ops[0]));
}

static AstExpr *parse_equality(Parser *parser) {
    static const TokenType ops[] = {TOKEN_EQUAL_EQUAL, TOKEN_BANG_EQUAL};
    return parse_binary(parser, parse_comparison, ops, sizeof(ops) / sizeof(ops[0]));
}

static AstExpr *parse_and(Parser *parser) {
    static const TokenType ops[] = {TOKEN_AND_AND};
    return parse_binary(parser, parse_equality, ops, 1);
}

static AstExpr *parse_or(Parser *parser) {
    static const TokenType ops[] = {TOKEN_PIPE_PIPE};
    return parse_binary(parser, parse_and, ops, 1);
}

static AstExpr *parse_expression(Parser *parser) {
    return parse_or(parser);
}

static AstStmt *parse_block(Parser *parser) {
    Token open = parser->previous;
    AstStmt *block = alloc_stmt(parser, AST_STMT_BLOCK, open);
    if (!block)
        return NULL;

    size_t cap = 0;
    while (!check(parser, TOKEN_RIGHT_BRACE) && !check(parser, TOKEN_EOF)) {
        AstStmt *stmt = parse_statement(parser);
        if (!stmt) {
            ast_stmt_free(block);
            return NULL;
        }

        if (block->as.block.count == cap) {
            AstStmt **grown = grow_array(
                block->as.block.stmts, sizeof(AstStmt *), &cap
            );
            if (!grown) {
                ast_stmt_free(stmt);
                ast_stmt_free(block);
                set_error(parser, parser->current, "out of memory");
                return NULL;
            }
            block->as.block.stmts = grown;
        }

        block->as.block.stmts[block->as.block.count++] = stmt;
    }

    if (!consume(parser, TOKEN_RIGHT_BRACE, "expected '}' after block")) {
        ast_stmt_free(block);
        return NULL;
    }

    return block;
}

static bool is_word_token(Token token, const char *word) {
    return token.type == TOKEN_IDENTIFIER && token.length == strlen(word) && memcmp(token.start, word, token.length) == 0;
}

// align(4096) after a variable's type, for page tables and stacks the cpu wants on a boundary
static bool parse_align(Parser *parser, Token *out) {
    if (!is_word_token(parser->current, "align"))
        return true;
    advance_token(parser);
    if (!consume(parser, TOKEN_LEFT_PAREN, "expected '(' after align") ||
        !consume(parser, TOKEN_INTEGER, "expected a number in align(...)"))
        return false;
    *out = parser->previous;
    return consume(parser, TOKEN_RIGHT_PAREN, "expected ')' after the alignment");
}

static AstStmt *parse_var_decl(Parser *parser, bool is_mutable, Token start_tok) {
    if (!consume(parser, TOKEN_IDENTIFIER, "expected variable name"))
        return NULL;

    Token name = parser->previous;
    AstType *type = NULL;
    Token align = {0};

    if (match(parser, TOKEN_COLON) && (!(type = parse_type(parser)) || !parse_align(parser, &align))) {
        ast_type_free(type);
        return NULL;
    }

    AstExpr *value = NULL;
    if (consume(parser, TOKEN_EQUAL, "expected '=' in variable declaration"))
        value = parse_expression(parser);

    if (!value || !consume(parser, TOKEN_SEMICOLON, "expected ';' after variable declaration")) {
        ast_type_free(type);
        ast_expr_free(value);
        return NULL;
    }

    AstStmt *stmt = alloc_stmt(parser, AST_STMT_VAR_DECL, start_tok);
    if (!stmt) {
        ast_type_free(type);
        ast_expr_free(value);
        return NULL;
    }

    stmt->as.var_decl.is_mutable = is_mutable;
    stmt->as.var_decl.has_type = type != NULL;
    stmt->as.var_decl.name = name;
    stmt->as.var_decl.type = type;
    stmt->as.var_decl.align = align;
    stmt->as.var_decl.value = value;
    return stmt;
}

static bool add_param(Parser *parser, AstParam **params, size_t *count, size_t *capacity, AstParam param) {
    if (*count == *capacity) {
        AstParam *grown = grow_array(*params, sizeof(AstParam), capacity);
        if (!grown) {
            set_error(parser, param.name, "out of memory");
            return false;
        }
        *params = grown;
    }

    (*params)[(*count)++] = param;
    return true;
}

static bool is_self(Token token) {
    return token.type == TOKEN_IDENTIFIER && token.length == 4 && memcmp(token.start, "self", 4) == 0;
}

// a method may start with `self` or `mut self`, stmt keeps which one
static bool parse_self(Parser *parser, AstStmt *stmt) {
    bool is_mutable = check(parser, TOKEN_KW_MUT) && is_self(parser->next);
    bool is_ref = check(parser, TOKEN_AMP) && is_self(parser->next);
    if (!is_mutable && !is_ref && !is_self(parser->current))
        return true;

    if (is_mutable || is_ref)
        advance_token(parser);
    stmt->as.func_decl.has_self = true;
    stmt->as.func_decl.self_mutable = is_mutable;
    stmt->as.func_decl.self_ref = is_ref;
    stmt->as.func_decl.self_name = parser->current;
    advance_token(parser);

    return check(parser, TOKEN_RIGHT_PAREN) || consume(parser, TOKEN_COMMA, "expected ',' or ')' after self");
}

// reads `name: type, ...` up to and including the closing paren
// references only appear here, so they can never outlive the call that made them
static AstType *parse_param_type(Parser *parser) {
    if (!match(parser, TOKEN_AMP))
        return parse_type(parser);

    Token amp = parser->previous;
    bool is_mut = match(parser, TOKEN_KW_MUT);
    AstType *elem = parse_type(parser);
    AstType *type = elem ? calloc(1, sizeof(AstType)) : NULL;
    if (!type) {
        if (elem)
            set_error(parser, amp, "out of memory");
        ast_type_free(elem);
        return NULL;
    }

    *type = (AstType){.kind = AST_TYPE_REF, .name = amp, .elem = elem, .is_mut = is_mut};
    return type;
}

static bool parse_params(Parser *parser, AstParam **out_params, size_t *out_count) {
    AstParam *params = NULL;
    size_t count = 0;
    size_t capacity = 0;

    if (!check(parser, TOKEN_RIGHT_PAREN)) {
        do {
            if (!consume(parser, TOKEN_IDENTIFIER, "expected parameter name"))
                goto fail;

            AstParam param = {.name = parser->previous};

            if (!consume(parser, TOKEN_COLON, "expected ':' after parameter name") ||
                !(param.type = parse_param_type(parser)))
                goto fail;

            if (!add_param(parser, &params, &count, &capacity, param)) {
                ast_type_free(param.type);
                goto fail;
            }
        } while (match(parser, TOKEN_COMMA));
    }

    if (!consume(parser, TOKEN_RIGHT_PAREN, "expected ')' after parameters"))
        goto fail;

    *out_params = params;
    *out_count = count;
    return true;

fail:
    free_params(params, count);
    return false;
}

// the [T, U] after a generic declaration's name, nothing when there is no bracket
static bool parse_type_params(Parser *parser, Token **out, size_t *count) {
    *out = NULL;
    *count = 0;
    if (!match(parser, TOKEN_LEFT_BRACKET))
        return true;

    size_t capacity = 0;
    do {
        if (!consume(parser, TOKEN_IDENTIFIER, "expected type parameter name"))
            return false;

        if (*count == capacity) {
            Token *grown = grow_array(*out, sizeof(Token), &capacity);
            if (!grown) {
                set_error(parser, parser->previous, "out of memory");
                return false;
            }
            *out = grown;
        }
        (*out)[(*count)++] = parser->previous;
    } while (match(parser, TOKEN_COMMA));

    return consume(parser, TOKEN_RIGHT_BRACKET, "expected ']' after type parameters");
}

static void free_fields(AstField *fields, size_t count) {
    for (size_t i = 0; i < count; i++)
        ast_type_free(fields[i].type);
    free(fields);
}

// struct Name { field: type, ... }
static AstStmt *parse_struct_decl(Parser *parser, Token start_tok) {
    if (!consume(parser, TOKEN_IDENTIFIER, "expected struct name"))
        return NULL;

    Token name = parser->previous;
    Token *type_params;
    size_t type_param_count;
    if (!parse_type_params(parser, &type_params, &type_param_count))
        return NULL;
    // struct Gdtr packed { }, for layouts the hardware fixes
    bool is_packed = is_word_token(parser->current, "packed");
    if (is_packed)
        advance_token(parser);
    if (!consume(parser, TOKEN_LEFT_BRACE, "expected '{' after struct name")) {
        free(type_params);
        return NULL;
    }

    AstField *fields = NULL;
    size_t count = 0;
    size_t capacity = 0;

    while (!check(parser, TOKEN_RIGHT_BRACE)) {
        AstField field = {0};
        if (!parse_field_name(parser, &field.name) || !(field.type = parse_type(parser)))
            goto fail;

        if (count == capacity) {
            AstField *grown = grow_array(fields, sizeof(AstField), &capacity);
            if (!grown) {
                set_error(parser, field.name, "out of memory");
                ast_type_free(field.type);
                goto fail;
            }
            fields = grown;
        }
        fields[count++] = field;

        if (!match(parser, TOKEN_COMMA))
            break;
    }

    AstStmt *stmt = NULL;
    if (!consume(parser, TOKEN_RIGHT_BRACE, "expected '}' after struct fields") ||
        !(stmt = alloc_stmt(parser, AST_STMT_STRUCT_DECL, start_tok)))
        goto fail;

    stmt->as.struct_decl.name = name;
    stmt->as.struct_decl.type_params = type_params;
    stmt->as.struct_decl.type_param_count = type_param_count;
    stmt->as.struct_decl.fields = fields;
    stmt->as.struct_decl.count = count;
    stmt->as.struct_decl.is_packed = is_packed;
    return stmt;

fail:
    free(type_params);
    free_fields(fields, count);
    return NULL;
}

// the statement is made first so a method can note its self parameter in it
static AstStmt *parse_func_decl(Parser *parser, bool is_ikwid, bool is_method, Token start_tok) {
    if (!consume(parser, TOKEN_IDENTIFIER, "expected function name"))
        return NULL;

    AstStmt *stmt = alloc_stmt(parser, AST_STMT_FUNC_DECL, start_tok);
    if (!stmt)
        return NULL;

    stmt->as.func_decl.is_ikwid = is_ikwid;
    stmt->as.func_decl.is_extern = start_tok.type == TOKEN_KW_EXTERN;
    stmt->as.func_decl.name = parser->previous;

    bool ok = parse_type_params(parser, &stmt->as.func_decl.type_params, &stmt->as.func_decl.type_param_count) &&
              consume(parser, TOKEN_LEFT_PAREN, "expected '(' after function name") &&
              (!is_method || parse_self(parser, stmt)) &&
              parse_params(parser, &stmt->as.func_decl.params, &stmt->as.func_decl.param_count);

    if (ok && match(parser, TOKEN_ARROW))
        ok = (stmt->as.func_decl.return_type = parse_type(parser)) != NULL;
    stmt->as.func_decl.has_return_type = stmt->as.func_decl.return_type != NULL;

    // a c function ends at its signature, one with a body is nili code that c can call
    bool has_body = !stmt->as.func_decl.is_extern || (ok && !match(parser, TOKEN_SEMICOLON));
    const char *wanted = stmt->as.func_decl.is_extern ? "expected ';' or '{' after extern function"
                                                     : "expected '{' before function body";
    if (has_body)
        ok = ok && consume(parser, TOKEN_LEFT_BRACE, wanted) && (stmt->as.func_decl.body = parse_block(parser)) != NULL;

    if (!ok) {
        ast_stmt_free(stmt);
        return NULL;
    }
    return stmt;
}

static void free_variants(AstVariant *variants, size_t count) {
    for (size_t i = 0; i < count; i++) {
        for (size_t t = 0; t < variants[i].count; t++)
            ast_type_free(variants[i].types[t]);
        free(variants[i].types);
    }
    free(variants);
}

// the (type, ...) after a variant name
static bool parse_variant_types(Parser *parser, AstVariant *variant) {
    size_t capacity = 0;
    do {
        AstType *type = parse_type(parser);
        if (!type)
            return false;

        if (variant->count == capacity) {
            AstType **grown = grow_array(variant->types, sizeof(AstType *), &capacity);
            if (!grown) {
                set_error(parser, variant->name, "out of memory");
                ast_type_free(type);
                return false;
            }
            variant->types = grown;
        }
        variant->types[variant->count++] = type;
    } while (match(parser, TOKEN_COMMA));

    return consume(parser, TOKEN_RIGHT_PAREN, "expected ')' after variant types");
}

// enum Name { A, B(int, str), ... }
static AstStmt *parse_enum_decl(Parser *parser, Token start_tok) {
    if (!consume(parser, TOKEN_IDENTIFIER, "expected enum name"))
        return NULL;

    Token name = parser->previous;
    Token *type_params;
    size_t type_param_count;
    if (!parse_type_params(parser, &type_params, &type_param_count) ||
        !consume(parser, TOKEN_LEFT_BRACE, "expected '{' after enum name")) {
        free(type_params);
        return NULL;
    }

    AstVariant *variants = NULL;
    size_t count = 0;
    size_t capacity = 0;

    while (!check(parser, TOKEN_RIGHT_BRACE)) {
        if (!consume(parser, TOKEN_IDENTIFIER, "expected variant name"))
            goto fail;

        if (count == capacity) {
            AstVariant *grown = grow_array(variants, sizeof(AstVariant), &capacity);
            if (!grown) {
                set_error(parser, parser->previous, "out of memory");
                goto fail;
            }
            variants = grown;
        }

        AstVariant *variant = &variants[count++];
        *variant = (AstVariant){.name = parser->previous};
        if (match(parser, TOKEN_LEFT_PAREN) && !parse_variant_types(parser, variant))
            goto fail;

        if (!match(parser, TOKEN_COMMA))
            break;
    }

    AstStmt *stmt = NULL;
    if (!consume(parser, TOKEN_RIGHT_BRACE, "expected '}' after enum variants") ||
        !(stmt = alloc_stmt(parser, AST_STMT_ENUM_DECL, start_tok)))
        goto fail;

    stmt->as.enum_decl.name = name;
    stmt->as.enum_decl.type_params = type_params;
    stmt->as.enum_decl.type_param_count = type_param_count;
    stmt->as.enum_decl.variants = variants;
    stmt->as.enum_decl.count = count;
    return stmt;

fail:
    free(type_params);
    free_variants(variants, count);
    return NULL;
}

// `_` or Enum.Variant with optional (name, ...) bindings
static bool parse_pattern(Parser *parser, AstMatchArm *arm) {
    Token first = parser->current;
    if (!consume(parser, TOKEN_IDENTIFIER, "expected pattern"))
        return false;

    if (first.length == 1 && first.start[0] == '_') {
        arm->is_wildcard = true;
        return true;
    }

    arm->variant = first;
    if (match(parser, TOKEN_DOT)) {
        if (!consume(parser, TOKEN_IDENTIFIER, "expected variant name"))
            return false;
        arm->has_enum_name = true;
        arm->enum_name = first;
        arm->variant = parser->previous;
    }

    // module.Enum.Variant
    if (arm->has_enum_name && match(parser, TOKEN_DOT)) {
        if (!consume(parser, TOKEN_IDENTIFIER, "expected variant name"))
            return false;
        arm->has_module = true;
        arm->module = arm->enum_name;
        arm->enum_name = arm->variant;
        arm->variant = parser->previous;
    }

    if (!match(parser, TOKEN_LEFT_PAREN))
        return true;

    size_t capacity = 0;
    do {
        if (!consume(parser, TOKEN_IDENTIFIER, "expected a name to bind"))
            return false;

        if (arm->binding_count == capacity) {
            Token *grown = grow_array(arm->bindings, sizeof(Token), &capacity);
            if (!grown) {
                set_error(parser, parser->previous, "out of memory");
                return false;
            }
            arm->bindings = grown;
        }
        arm->bindings[arm->binding_count++] = parser->previous;
    } while (match(parser, TOKEN_COMMA));

    return consume(parser, TOKEN_RIGHT_PAREN, "expected ')' after bindings");
}

// match value { pattern => { ... } ... }
static AstStmt *parse_match(Parser *parser, Token start_tok) {
    AstStmt *stmt = alloc_stmt(parser, AST_STMT_MATCH, start_tok);
    if (!stmt)
        return NULL;

    size_t capacity = 0;
    bool ok = (stmt->as.match.value = parse_header(parser)) != NULL &&
              consume(parser, TOKEN_LEFT_BRACE, "expected '{' after match value");

    while (ok && !check(parser, TOKEN_RIGHT_BRACE)) {
        if (stmt->as.match.count == capacity) {
            AstMatchArm *grown = grow_array(stmt->as.match.arms, sizeof(AstMatchArm), &capacity);
            if (!grown) {
                set_error(parser, parser->current, "out of memory");
                ok = false;
                break;
            }
            stmt->as.match.arms = grown;
        }

        // counted before parsing so a half read arm is freed with the rest
        AstMatchArm *arm = &stmt->as.match.arms[stmt->as.match.count++];
        *arm = (AstMatchArm){0};
        ok = parse_pattern(parser, arm) &&
             consume(parser, TOKEN_FAT_ARROW, "expected '=>' after pattern") &&
             consume(parser, TOKEN_LEFT_BRACE, "expected '{' after '=>'") &&
             (arm->body = parse_block(parser)) != NULL;

        match(parser, TOKEN_COMMA);
    }

    if (!ok || !consume(parser, TOKEN_RIGHT_BRACE, "expected '}' after match arms")) {
        ast_stmt_free(stmt);
        return NULL;
    }
    return stmt;
}

// impl Name { func ... }
static AstStmt *parse_impl(Parser *parser, Token start_tok) {
    if (!consume(parser, TOKEN_IDENTIFIER, "expected type name after 'impl'"))
        return NULL;

    AstStmt *stmt = alloc_stmt(parser, AST_STMT_IMPL, start_tok);
    if (!stmt)
        return NULL;
    stmt->as.impl.name = parser->previous;

    size_t capacity = 0;
    bool ok = parse_type_params(parser, &stmt->as.impl.type_params, &stmt->as.impl.type_param_count) &&
              consume(parser, TOKEN_LEFT_BRACE, "expected '{' after impl name");

    while (ok && !check(parser, TOKEN_RIGHT_BRACE)) {
        AstStmt *method = NULL;
        ok = consume(parser, TOKEN_KW_FUNC, "expected 'func' in impl block") &&
             (method = parse_func_decl(parser, false, true, parser->previous)) != NULL;

        if (ok && stmt->as.impl.count == capacity) {
            AstStmt **grown = grow_array(stmt->as.impl.methods, sizeof(AstStmt *), &capacity);
            if (!grown) {
                set_error(parser, start_tok, "out of memory");
                ast_stmt_free(method);
                ok = false;
            } else {
                stmt->as.impl.methods = grown;
            }
        }

        if (ok)
            stmt->as.impl.methods[stmt->as.impl.count++] = method;
    }

    if (!ok || !consume(parser, TOKEN_RIGHT_BRACE, "expected '}' after impl block")) {
        ast_stmt_free(stmt);
        return NULL;
    }
    return stmt;
}

static AstStmt *parse_if_stmt(Parser *parser, Token start_tok) {
    AstExpr *condition = parse_header(parser);
    if (!condition)
        return NULL;

    if (!consume(parser, TOKEN_LEFT_BRACE, "expected '{' after if condition")) {
        ast_expr_free(condition);
        return NULL;
    }

    AstStmt *then_branch = parse_block(parser);
    if (!then_branch) {
        ast_expr_free(condition);
        return NULL;
    }

    AstStmt *else_branch = NULL;
    if (match(parser, TOKEN_KW_ELSE)) {
        if (match(parser, TOKEN_KW_IF)) {
            else_branch = parse_if_stmt(parser, parser->previous);
        } else if (consume(parser, TOKEN_LEFT_BRACE, "expected '{' or 'if' after 'else'")) {
            else_branch = parse_block(parser);
        }

        if (!else_branch) {
            ast_expr_free(condition);
            ast_stmt_free(then_branch);
            return NULL;
        }
    }

    AstStmt *stmt = alloc_stmt(parser, AST_STMT_IF, start_tok);
    if (!stmt) {
        ast_expr_free(condition);
        ast_stmt_free(then_branch);
        ast_stmt_free(else_branch);
        return NULL;
    }

    stmt->as.if_stmt.condition = condition;
    stmt->as.if_stmt.then_branch = then_branch;
    stmt->as.if_stmt.else_branch = else_branch;
    return stmt;
}

static AstStmt *parse_while_stmt(Parser *parser, Token start_tok) {
    AstExpr *condition = parse_header(parser);
    if (!condition)
        return NULL;

    if (!consume(parser, TOKEN_LEFT_BRACE, "expected '{' after while condition")) {
        ast_expr_free(condition);
        return NULL;
    }

    AstStmt *body = parse_block(parser);
    if (!body) {
        ast_expr_free(condition);
        return NULL;
    }

    AstStmt *stmt = alloc_stmt(parser, AST_STMT_WHILE, start_tok);
    if (!stmt) {
        ast_expr_free(condition);
        ast_stmt_free(body);
        return NULL;
    }

    stmt->as.while_stmt.condition = condition;
    stmt->as.while_stmt.body = body;
    return stmt;
}

static AstStmt *parse_for_stmt(Parser *parser, Token start_tok) {
    if (!consume(parser, TOKEN_IDENTIFIER, "expected loop variable after 'for'"))
        return NULL;
    Token var = parser->previous;

    if (!consume(parser, TOKEN_KW_IN, "expected 'in' after loop variable"))
        return NULL;

    AstExpr *start = parse_header(parser);
    if (!start)
        return NULL;

    // without a range it goes over the items of start, sema turns that into a range over their positions
    bool inclusive = check(parser, TOKEN_DOT_DOT_EQUAL);
    bool is_range = match(parser, TOKEN_DOT_DOT) || match(parser, TOKEN_DOT_DOT_EQUAL);
    AstExpr *end = is_range ? parse_header(parser) : NULL;
    if (is_range && !end) {
        ast_expr_free(start);
        return NULL;
    }

    AstStmt *body = NULL;
    if (consume(parser, TOKEN_LEFT_BRACE, "expected '{' after for header"))
        body = parse_block(parser);

    AstStmt *stmt = body ? alloc_stmt(parser, AST_STMT_FOR, start_tok) : NULL;
    if (!stmt) {
        ast_expr_free(start);
        ast_expr_free(end);
        ast_stmt_free(body);
        return NULL;
    }

    stmt->as.for_stmt.var = var;
    stmt->as.for_stmt.start = start;
    stmt->as.for_stmt.end = end;
    stmt->as.for_stmt.inclusive = inclusive;
    stmt->as.for_stmt.body = body;
    return stmt;
}

static AstStmt *parse_jump_stmt(Parser *parser, AstStmtKind kind, Token start_tok) {
    if (!consume(parser, TOKEN_SEMICOLON, kind == AST_STMT_BREAK ? "expected ';' after break" : "expected ';' after continue"))
        return NULL;

    return alloc_stmt(parser, kind, start_tok);
}

static AstStmt *parse_return_stmt(Parser *parser, Token start_tok) {
    AstExpr *value = NULL;
    if (!check(parser, TOKEN_SEMICOLON)) {
        value = parse_expression(parser);
        if (!value)
            return NULL;
    }

    if (!consume(parser, TOKEN_SEMICOLON, "expected ';' after return")) {
        ast_expr_free(value);
        return NULL;
    }

    AstStmt *stmt = alloc_stmt(parser, AST_STMT_RETURN, start_tok);
    if (!stmt) {
        ast_expr_free(value);
        return NULL;
    }

    stmt->as.ret.value = value;
    return stmt;
}

static bool is_assign_op(TokenType type) {
    return type == TOKEN_EQUAL || type == TOKEN_PLUS_EQUAL || type == TOKEN_MINUS_EQUAL ||
           type == TOKEN_STAR_EQUAL || type == TOKEN_SLASH_EQUAL || type == TOKEN_PERCENT_EQUAL ||
           type == TOKEN_AMP_EQUAL || type == TOKEN_PIPE_EQUAL || type == TOKEN_CARET_EQUAL ||
           type == TOKEN_LESS_LESS_EQUAL || type == TOKEN_GREATER_GREATER_EQUAL;
}

static AstStmt *parse_assign(Parser *parser, AstExpr *target, Token start_tok) {
    TokenType op = parser->previous.type;
    AstExpr *value = parse_expression(parser);
    if (!value) {
        ast_expr_free(target);
        return NULL;
    }

    if (!consume(parser, TOKEN_SEMICOLON, "expected ';' after assignment")) {
        ast_expr_free(target);
        ast_expr_free(value);
        return NULL;
    }

    AstStmt *stmt = alloc_stmt(parser, AST_STMT_ASSIGN, start_tok);
    if (!stmt) {
        ast_expr_free(target);
        ast_expr_free(value);
        return NULL;
    }

    stmt->as.assign.op = op;
    stmt->as.assign.target = target;
    stmt->as.assign.value = value;
    return stmt;
}

static AstStmt *parse_expr_stmt(Parser *parser) {
    Token start_tok = parser->current;
    AstExpr *expr = parse_expression(parser);
    if (!expr)
        return NULL;

    if (is_assign_op(parser->current.type)) {
        advance_token(parser);
        return parse_assign(parser, expr, start_tok);
    }

    if (!consume(parser, TOKEN_SEMICOLON, "expected ';' after expression")) {
        ast_expr_free(expr);
        return NULL;
    }

    AstStmt *stmt = alloc_stmt(parser, AST_STMT_EXPR, start_tok);
    if (!stmt) {
        ast_expr_free(expr);
        return NULL;
    }

    stmt->as.expr.expr = expr;
    return stmt;
}

static AstStmt *parse_statement(Parser *parser) {
    if (match(parser, TOKEN_KW_IKWID)) {
        Token start_tok = parser->previous;
        if (match(parser, TOKEN_LEFT_BRACE)) {
            AstStmt *body = parse_block(parser);
            AstStmt *stmt = body ? alloc_stmt(parser, AST_STMT_IKWID, start_tok) : NULL;
            if (!stmt) {
                ast_stmt_free(body);
                return NULL;
            }
            stmt->as.ikwid.body = body;
            return stmt;
        }
        if (!consume(parser, TOKEN_KW_FUNC, "expected 'func' or '{' after 'ikwid'"))
            return NULL;
        return parse_func_decl(parser, true, false, start_tok);
    }

    if (match(parser, TOKEN_KW_FUNC))
        return parse_func_decl(parser, false, false, parser->previous);

    if (match(parser, TOKEN_KW_STRUCT))
        return parse_struct_decl(parser, parser->previous);

    if (match(parser, TOKEN_KW_IMPL))
        return parse_impl(parser, parser->previous);

    if (match(parser, TOKEN_KW_ENUM))
        return parse_enum_decl(parser, parser->previous);

    if (match(parser, TOKEN_KW_MATCH))
        return parse_match(parser, parser->previous);

    if (match(parser, TOKEN_KW_MUT))
        return parse_var_decl(parser, true, parser->previous);

    if (match(parser, TOKEN_KW_IF))
        return parse_if_stmt(parser, parser->previous);

    if (match(parser, TOKEN_KW_WHILE))
        return parse_while_stmt(parser, parser->previous);

    if (match(parser, TOKEN_KW_FOR))
        return parse_for_stmt(parser, parser->previous);

    if (match(parser, TOKEN_KW_DEFER)) {
        Token start_tok = parser->previous;
        AstStmt *body = parse_statement(parser);
        AstStmt *stmt = body ? alloc_stmt(parser, AST_STMT_DEFER, start_tok) : NULL;
        if (!stmt) {
            ast_stmt_free(body);
            return NULL;
        }
        stmt->as.defer.body = body;
        return stmt;
    }

    if (match(parser, TOKEN_KW_BREAK))
        return parse_jump_stmt(parser, AST_STMT_BREAK, parser->previous);

    if (match(parser, TOKEN_KW_CONTINUE))
        return parse_jump_stmt(parser, AST_STMT_CONTINUE, parser->previous);

    if (match(parser, TOKEN_KW_RETURN))
        return parse_return_stmt(parser, parser->previous);

    if (match(parser, TOKEN_LEFT_BRACE))
        return parse_block(parser);

    // ident followed by '=' or ':' starts a variable binding
    if (check(parser, TOKEN_IDENTIFIER) &&
        (parser->next.type == TOKEN_EQUAL || parser->next.type == TOKEN_COLON)) {
        return parse_var_decl(parser, false, parser->current);
    }

    return parse_expr_stmt(parser);
}

void parser_init(Parser *parser, Lexer *lexer) {
    parser->lexer = lexer;
    parser->had_error = false;
    parser->error_line = 0;
    parser->error_column = 0;
    parser->error_message[0] = '\0';
    parser->previous = (Token){0};
    parser->no_struct_literal = false;

    parser->current = lexer_next(lexer);
    if (parser->current.type == TOKEN_ERROR) {
        set_error(parser, parser->current, "invalid token");
        parser->next = parser->current;
        return;
    }

    parser->next = lexer_next(lexer);
}

// import a.b.c;
static AstStmt *parse_import(Parser *parser, Token start_tok) {
    AstStmt *stmt = alloc_stmt(parser, AST_STMT_IMPORT, start_tok);
    if (!stmt)
        return NULL;

    size_t capacity = 0;
    bool ok = true;
    do {
        ok = consume(parser, TOKEN_IDENTIFIER, "expected module name");
        if (ok && stmt->as.import.count == capacity) {
            Token *grown = grow_array(stmt->as.import.path, sizeof(Token), &capacity);
            if (!grown) {
                set_error(parser, parser->previous, "out of memory");
                ok = false;
            } else {
                stmt->as.import.path = grown;
            }
        }
        if (ok)
            stmt->as.import.path[stmt->as.import.count++] = parser->previous;
    } while (ok && match(parser, TOKEN_DOT));

    if (!ok || !consume(parser, TOKEN_SEMICOLON, "expected ';' after import")) {
        ast_stmt_free(stmt);
        return NULL;
    }
    return stmt;
}

// extern func name(...) -> T;
static AstStmt *parse_extern(Parser *parser) {
    Token start_tok = parser->previous;
    if (!consume(parser, TOKEN_KW_FUNC, "expected 'func' after 'extern'"))
        return NULL;
    return parse_func_decl(parser, false, false, start_tok);
}

// imports, externs and pub only make sense at the top of a file
static AstStmt *parse_top_level(Parser *parser) {
    if (match(parser, TOKEN_KW_IMPORT))
        return parse_import(parser, parser->previous);
    if (match(parser, TOKEN_KW_EXTERN))
        return parse_extern(parser);
    if (!match(parser, TOKEN_KW_PUB))
        return parse_statement(parser);

    Token pub = parser->previous;
    AstStmt *stmt = match(parser, TOKEN_KW_EXTERN) ? parse_extern(parser) : parse_statement(parser);
    if (!stmt)
        return NULL;

    switch (stmt->kind) {
        case AST_STMT_FUNC_DECL:
            stmt->as.func_decl.is_pub = true;
            return stmt;
        case AST_STMT_STRUCT_DECL:
            stmt->as.struct_decl.is_pub = true;
            return stmt;
        case AST_STMT_ENUM_DECL:
            stmt->as.enum_decl.is_pub = true;
            return stmt;
        case AST_STMT_VAR_DECL:
            stmt->as.var_decl.is_pub = true;
            return stmt;
        default:
            set_error(parser, pub, "only functions, structs, enums and variables can be pub");
            ast_stmt_free(stmt);
            return NULL;
    }
}

AstProgram *parser_parse(Parser *parser) {
    AstProgram *program = calloc(1, sizeof(AstProgram));
    if (!program) {
        set_error(parser, parser->current, "out of memory");
        return NULL;
    }

    size_t cap = 0;
    while (!check(parser, TOKEN_EOF)) {
        AstStmt *stmt = parse_top_level(parser);
        if (!stmt) {
            ast_program_free(program);
            return NULL;
        }

        if (program->count == cap) {
            AstStmt **grown = grow_array(program->stmts, sizeof(AstStmt *), &cap);
            if (!grown) {
                ast_stmt_free(stmt);
                ast_program_free(program);
                set_error(parser, parser->current, "out of memory");
                return NULL;
            }
            program->stmts = grown;
        }

        program->stmts[program->count++] = stmt;
    }

    return program;
}
