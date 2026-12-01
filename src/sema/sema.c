#include <nili/sema.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Token name;
    bool is_mutable;
    Type type;
} Symbol;

typedef struct Scope Scope;

struct Scope {
    Scope *parent;
    Symbol *symbols;
    size_t count;
    size_t capacity;
};

static void set_error(Sema *sema, uint32_t line, uint32_t column, const char *format, ...) {
    if (sema->had_error)
        return;

    sema->had_error = true;
    sema->error_line = line;
    sema->error_column = column;

    va_list args;
    va_start(args, format);
    vsnprintf(sema->error_message, sizeof(sema->error_message), format, args);
    va_end(args);
}

static const char *type_name(Type type) {
    switch (type) {
        case TYPE_UNKNOWN: return "unknown";
        case TYPE_INT: return "int";
        case TYPE_UINT: return "uint";
        case TYPE_FLOAT: return "float";
        case TYPE_BOOL: return "bool";
        case TYPE_CHAR: return "char";
        case TYPE_STR: return "str";
        case TYPE_FUNC: return "func";
    }

    return "unknown";
}

static bool is_numeric(Type type) {
    return type == TYPE_INT || type == TYPE_UINT || type == TYPE_FLOAT;
}

static bool same_name(Token a, Token b) {
    return a.length == b.length && memcmp(a.start, b.start, a.length) == 0;
}

static Symbol *scope_find(Scope *scope, Token name) {
    for (size_t i = 0; i < scope->count; i++) {
        if (same_name(scope->symbols[i].name, name))
            return &scope->symbols[i];
    }

    return NULL;
}

static Symbol *lookup(Scope *scope, Token name) {
    for (; scope; scope = scope->parent) {
        Symbol *symbol = scope_find(scope, name);
        if (symbol)
            return symbol;
    }

    return NULL;
}

static bool scope_add(Sema *sema, Scope *scope, Token name, bool is_mutable, Type type) {
    if (scope_find(scope, name)) {
        set_error(sema, name.line, name.column, "'%.*s' is already declared", (int)name.length, name.start);
        return false;
    }

    if (scope->count == scope->capacity) {
        size_t new_cap = scope->capacity == 0 ? 8 : scope->capacity * 2;
        Symbol *grown = realloc(scope->symbols, new_cap * sizeof(Symbol));
        if (!grown) {
            set_error(sema, name.line, name.column, "out of memory");
            return false;
        }

        scope->symbols = grown;
        scope->capacity = new_cap;
    }

    scope->symbols[scope->count++] = (Symbol){name, is_mutable, type};
    return true;
}

static void scope_free(Scope *scope) {
    free(scope->symbols);
}

static bool resolve_type(Sema *sema, Token token, Type *out) {
    switch (token.type) {
        case TOKEN_TYPE_INT: *out = TYPE_INT; return true;
        case TOKEN_TYPE_UINT: *out = TYPE_UINT; return true;
        case TOKEN_TYPE_FLOAT: *out = TYPE_FLOAT; return true;
        case TOKEN_TYPE_BOOL: *out = TYPE_BOOL; return true;
        case TOKEN_TYPE_CHAR: *out = TYPE_CHAR; return true;
        case TOKEN_TYPE_STR: *out = TYPE_STR; return true;
        default:
            set_error(sema, token.line, token.column, "unknown type '%.*s'", (int)token.length, token.start);
            return false;
    }
}

static bool is_int_literal(const AstExpr *expr) {
    if (expr->kind == AST_EXPR_UNARY)
        return is_int_literal(expr->as.unary.operand);
    return expr->kind == AST_EXPR_INT;
}

// shortcut: -9223372036854775808 is rejected since the literal is checked before the minus
static bool check_int_literal(Sema *sema, AstExpr *expr, Type expected) {
    Token token = expr->as.literal.token;
    Type type = expected == TYPE_UINT ? TYPE_UINT : TYPE_INT;
    uint64_t max = type == TYPE_UINT ? UINT64_MAX : INT64_MAX;
    uint64_t value = 0;

    for (size_t i = 0; i < token.length; i++) {
        uint64_t digit = (uint64_t)(token.start[i] - '0');
        if (value > (max - digit) / 10) {
            set_error(sema, expr->line, expr->column, "integer literal out of range for %s", type_name(type));
            return false;
        }
        value = value * 10 + digit;
    }

    expr->type = type;
    return true;
}

static bool check_expr(Sema *sema, Scope *scope, AstExpr *expr, Type expected);

static bool check_unary(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    AstExpr *operand = expr->as.unary.operand;
    if (!check_expr(sema, scope, operand, expected))
        return false;

    if (operand->type != TYPE_INT && operand->type != TYPE_FLOAT && operand->type != TYPE_UNKNOWN) {
        set_error(sema, expr->line, expr->column, "cannot negate %s", type_name(operand->type));
        return false;
    }

    expr->type = operand->type;
    return true;
}

static bool check_binary(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    TokenType op = expr->as.binary.op;
    bool is_arithmetic = op == TOKEN_PLUS || op == TOKEN_MINUS || op == TOKEN_STAR ||
                         op == TOKEN_SLASH || op == TOKEN_PERCENT;
    AstExpr *first = expr->as.binary.left;
    AstExpr *second = expr->as.binary.right;

    // check the non literal side first so `1 < u` makes the literal a uint
    if (is_int_literal(first) && !is_int_literal(second)) {
        first = expr->as.binary.right;
        second = expr->as.binary.left;
    }

    if (!check_expr(sema, scope, first, is_arithmetic ? expected : TYPE_UNKNOWN))
        return false;
    if (!check_expr(sema, scope, second, first->type))
        return false;

    Type left = expr->as.binary.left->type;
    Type right = expr->as.binary.right->type;

    if (left == TYPE_UNKNOWN || right == TYPE_UNKNOWN) {
        expr->type = is_arithmetic ? TYPE_UNKNOWN : TYPE_BOOL;
        return true;
    }

    if (left != right) {
        set_error(sema, expr->line, expr->column, "mismatched types %s and %s", type_name(left), type_name(right));
        return false;
    }

    bool is_equality = op == TOKEN_EQUAL_EQUAL || op == TOKEN_BANG_EQUAL;
    bool allowed = is_arithmetic ? is_numeric(left)
                 : is_equality ? true
                 : is_numeric(left) || left == TYPE_CHAR;

    if (!allowed) {
        set_error(sema, expr->line, expr->column, "operator not supported for %s", type_name(left));
        return false;
    }

    expr->type = is_arithmetic ? left : TYPE_BOOL;
    return true;
}

static bool check_call(Sema *sema, Scope *scope, AstExpr *expr) {
    AstExpr *callee = expr->as.call.callee;
    Symbol *symbol = callee->kind == AST_EXPR_IDENT ? lookup(scope, callee->as.ident.name) : NULL;

    if (symbol && symbol->type == TYPE_FUNC) {
        callee->type = TYPE_FUNC;
    } else {
        if (!check_expr(sema, scope, callee, TYPE_UNKNOWN))
            return false;
        set_error(sema, callee->line, callee->column, "only functions can be called");
        return false;
    }

    for (size_t i = 0; i < expr->as.call.arg_count; i++) {
        if (!check_expr(sema, scope, expr->as.call.args[i], TYPE_UNKNOWN))
            return false;
    }

    // shortcut: call results are untyped until function signatures are checked
    expr->type = TYPE_UNKNOWN;
    return true;
}

// expected is only a hint for integer literals, callers compare the result
static bool check_expr(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    switch (expr->kind) {
        case AST_EXPR_INT:
            return check_int_literal(sema, expr, expected);

        case AST_EXPR_FLOAT:
            expr->type = TYPE_FLOAT;
            return true;

        case AST_EXPR_STRING:
            expr->type = TYPE_STR;
            return true;

        case AST_EXPR_BOOL:
            expr->type = TYPE_BOOL;
            return true;

        case AST_EXPR_IDENT: {
            Token name = expr->as.ident.name;
            Symbol *symbol = lookup(scope, name);

            if (!symbol) {
                set_error(sema, name.line, name.column, "undefined name '%.*s'", (int)name.length, name.start);
                return false;
            }

            if (symbol->type == TYPE_FUNC) {
                set_error(sema, name.line, name.column, "function '%.*s' is not a value", (int)name.length, name.start);
                return false;
            }

            expr->type = symbol->type;
            return true;
        }

        case AST_EXPR_UNARY:
            return check_unary(sema, scope, expr, expected);

        case AST_EXPR_BINARY:
            return check_binary(sema, scope, expr, expected);

        case AST_EXPR_CALL:
            return check_call(sema, scope, expr);
    }

    return true;
}

static bool check_value(Sema *sema, Scope *scope, AstExpr *value, Type expected) {
    if (!check_expr(sema, scope, value, expected))
        return false;

    if (value->type != expected && value->type != TYPE_UNKNOWN && expected != TYPE_UNKNOWN) {
        set_error(sema, value->line, value->column, "expected %s, found %s", type_name(expected), type_name(value->type));
        return false;
    }

    return true;
}

static bool check_stmt(Sema *sema, Scope *scope, AstStmt *stmt);

static bool check_var_decl(Sema *sema, Scope *scope, AstStmt *stmt) {
    Token name = stmt->as.var_decl.name;
    AstExpr *value = stmt->as.var_decl.value;

    // plain `x = ...` on a visible name is an assignment
    if (!stmt->as.var_decl.is_mutable && !stmt->as.var_decl.has_type) {
        Symbol *existing = lookup(scope, name);

        if (existing && existing->type == TYPE_FUNC) {
            set_error(sema, name.line, name.column, "cannot assign to function '%.*s'", (int)name.length, name.start);
            return false;
        }

        if (existing && !existing->is_mutable) {
            set_error(sema, name.line, name.column, "cannot assign to immutable '%.*s'", (int)name.length, name.start);
            return false;
        }

        if (existing)
            return check_value(sema, scope, value, existing->type);
    }

    Type type = TYPE_UNKNOWN;

    if (stmt->as.var_decl.has_type && !resolve_type(sema, stmt->as.var_decl.type_name, &type))
        return false;

    if (!check_value(sema, scope, value, type))
        return false;

    if (!stmt->as.var_decl.has_type)
        type = value->type;

    return scope_add(sema, scope, name, stmt->as.var_decl.is_mutable, type);
}

static bool check_func_body(Sema *sema, Scope *scope, AstStmt *stmt) {
    Scope params = {.parent = scope};
    bool ok = true;

    for (size_t i = 0; ok && i < stmt->as.func_decl.param_count; i++) {
        AstParam param = stmt->as.func_decl.params[i];
        Type type;
        ok = resolve_type(sema, param.type_name, &type) &&
             scope_add(sema, &params, param.name, false, type);
    }

    if (ok)
        ok = check_stmt(sema, &params, stmt->as.func_decl.body);

    scope_free(&params);
    return ok;
}

static bool check_block(Sema *sema, Scope *scope, AstStmt *stmt) {
    Scope block = {.parent = scope};
    bool ok = true;

    for (size_t i = 0; ok && i < stmt->as.block.count; i++) {
        AstStmt *inner = stmt->as.block.stmts[i];

        if (inner->kind == AST_STMT_FUNC_DECL) {
            Token name = inner->as.func_decl.name;
            set_error(sema, name.line, name.column, "functions can only be declared at top level");
            ok = false;
        } else {
            ok = check_stmt(sema, &block, inner);
        }
    }

    scope_free(&block);
    return ok;
}

static bool check_stmt(Sema *sema, Scope *scope, AstStmt *stmt) {
    switch (stmt->kind) {
        case AST_STMT_VAR_DECL:
            return check_var_decl(sema, scope, stmt);

        case AST_STMT_FUNC_DECL:
            return check_func_body(sema, scope, stmt);

        case AST_STMT_RETURN:
            return !stmt->as.ret.value || check_expr(sema, scope, stmt->as.ret.value, TYPE_UNKNOWN);

        case AST_STMT_EXPR:
            return check_expr(sema, scope, stmt->as.expr.expr, TYPE_UNKNOWN);

        case AST_STMT_BLOCK:
            return check_block(sema, scope, stmt);
    }

    return true;
}

// functions are collected first so they can be called before they appear
static bool declare_funcs(Sema *sema, Scope *builtins, Scope *globals, const AstProgram *program) {
    for (size_t i = 0; i < program->count; i++) {
        const AstStmt *stmt = program->stmts[i];
        if (stmt->kind != AST_STMT_FUNC_DECL)
            continue;

        Token name = stmt->as.func_decl.name;
        bool is_builtin = scope_find(builtins, name) != NULL;

        if (stmt->as.func_decl.is_ikwid && !is_builtin) {
            set_error(sema, name.line, name.column, "ikwid func '%.*s' overrides nothing", (int)name.length, name.start);
            return false;
        }

        if (!stmt->as.func_decl.is_ikwid && is_builtin) {
            set_error(sema, name.line, name.column, "'%.*s' is a builtin, use ikwid func to override", (int)name.length, name.start);
            return false;
        }

        Type return_type;
        if (stmt->as.func_decl.has_return_type &&
            !resolve_type(sema, stmt->as.func_decl.return_type, &return_type))
            return false;

        if (!scope_add(sema, globals, name, false, TYPE_FUNC))
            return false;
    }

    return true;
}

bool sema_check(Sema *sema, AstProgram *program) {
    sema->had_error = false;
    sema->error_line = 0;
    sema->error_column = 0;
    sema->error_message[0] = '\0';

    Scope builtins = {0};
    Scope globals = {.parent = &builtins};
    Token print_name = {TOKEN_IDENTIFIER, "print", 5, 0, 0};

    bool ok = scope_add(sema, &builtins, print_name, false, TYPE_FUNC) &&
              declare_funcs(sema, &builtins, &globals, program);

    for (size_t i = 0; ok && i < program->count; i++)
        ok = check_stmt(sema, &globals, program->stmts[i]);

    scope_free(&globals);
    scope_free(&builtins);
    return ok;
}
