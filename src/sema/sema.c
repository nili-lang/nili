#include <nili/sema.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Token name;
    bool is_mutable;
    bool is_func;
} Symbol;

typedef struct Scope Scope;

struct Scope {
    Scope *parent;
    Symbol *symbols;
    size_t count;
    size_t capacity;
};

static void set_error(Sema *sema, Token at, const char *format, ...) {
    if (sema->had_error)
        return;

    sema->had_error = true;
    sema->error_line = at.line;
    sema->error_column = at.column;

    va_list args;
    va_start(args, format);
    vsnprintf(sema->error_message, sizeof(sema->error_message), format, args);
    va_end(args);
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

static bool scope_add(Sema *sema, Scope *scope, Token name, bool is_mutable, bool is_func) {
    if (scope_find(scope, name)) {
        set_error(sema, name, "'%.*s' is already declared", (int)name.length, name.start);
        return false;
    }

    if (scope->count == scope->capacity) {
        size_t new_cap = scope->capacity == 0 ? 8 : scope->capacity * 2;
        Symbol *grown = realloc(scope->symbols, new_cap * sizeof(Symbol));
        if (!grown) {
            set_error(sema, name, "out of memory");
            return false;
        }

        scope->symbols = grown;
        scope->capacity = new_cap;
    }

    scope->symbols[scope->count++] = (Symbol){name, is_mutable, is_func};
    return true;
}

static void scope_free(Scope *scope) {
    free(scope->symbols);
}

static bool resolve_expr(Sema *sema, Scope *scope, const AstExpr *expr) {
    switch (expr->kind) {
        case AST_EXPR_INT:
        case AST_EXPR_FLOAT:
        case AST_EXPR_STRING:
        case AST_EXPR_BOOL:
            return true;

        case AST_EXPR_IDENT: {
            Token name = expr->as.ident.name;
            if (!lookup(scope, name)) {
                set_error(sema, name, "undefined name '%.*s'", (int)name.length, name.start);
                return false;
            }
            return true;
        }

        case AST_EXPR_UNARY:
            return resolve_expr(sema, scope, expr->as.unary.operand);

        case AST_EXPR_BINARY:
            return resolve_expr(sema, scope, expr->as.binary.left) &&
                   resolve_expr(sema, scope, expr->as.binary.right);

        case AST_EXPR_CALL:
            if (!resolve_expr(sema, scope, expr->as.call.callee))
                return false;
            for (size_t i = 0; i < expr->as.call.arg_count; i++) {
                if (!resolve_expr(sema, scope, expr->as.call.args[i]))
                    return false;
            }
            return true;
    }

    return true;
}

static bool resolve_stmt(Sema *sema, Scope *scope, const AstStmt *stmt);

static bool resolve_var_decl(Sema *sema, Scope *scope, const AstStmt *stmt) {
    if (!resolve_expr(sema, scope, stmt->as.var_decl.value))
        return false;

    Token name = stmt->as.var_decl.name;

    // plain `x = ...` on a visible name is an assignment
    if (!stmt->as.var_decl.is_mutable && !stmt->as.var_decl.has_type) {
        Symbol *existing = lookup(scope, name);

        if (existing && existing->is_func) {
            set_error(sema, name, "cannot assign to function '%.*s'", (int)name.length, name.start);
            return false;
        }

        if (existing && !existing->is_mutable) {
            set_error(sema, name, "cannot assign to immutable '%.*s'", (int)name.length, name.start);
            return false;
        }

        if (existing)
            return true;
    }

    return scope_add(sema, scope, name, stmt->as.var_decl.is_mutable, false);
}

static bool resolve_func_body(Sema *sema, Scope *scope, const AstStmt *stmt) {
    Scope params = {.parent = scope};
    bool ok = true;

    for (size_t i = 0; ok && i < stmt->as.func_decl.param_count; i++)
        ok = scope_add(sema, &params, stmt->as.func_decl.params[i].name, false, false);

    if (ok)
        ok = resolve_stmt(sema, &params, stmt->as.func_decl.body);

    scope_free(&params);
    return ok;
}

static bool resolve_block(Sema *sema, Scope *scope, const AstStmt *stmt) {
    Scope block = {.parent = scope};
    bool ok = true;

    for (size_t i = 0; ok && i < stmt->as.block.count; i++) {
        const AstStmt *inner = stmt->as.block.stmts[i];

        if (inner->kind == AST_STMT_FUNC_DECL) {
            set_error(sema, inner->as.func_decl.name, "functions can only be declared at top level");
            ok = false;
        } else {
            ok = resolve_stmt(sema, &block, inner);
        }
    }

    scope_free(&block);
    return ok;
}

static bool resolve_stmt(Sema *sema, Scope *scope, const AstStmt *stmt) {
    switch (stmt->kind) {
        case AST_STMT_VAR_DECL:
            return resolve_var_decl(sema, scope, stmt);

        case AST_STMT_FUNC_DECL:
            return resolve_func_body(sema, scope, stmt);

        case AST_STMT_RETURN:
            return !stmt->as.ret.value || resolve_expr(sema, scope, stmt->as.ret.value);

        case AST_STMT_EXPR:
            return resolve_expr(sema, scope, stmt->as.expr.expr);

        case AST_STMT_BLOCK:
            return resolve_block(sema, scope, stmt);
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
            set_error(sema, name, "ikwid func '%.*s' overrides nothing", (int)name.length, name.start);
            return false;
        }

        if (!stmt->as.func_decl.is_ikwid && is_builtin) {
            set_error(sema, name, "'%.*s' is a builtin, use ikwid func to override", (int)name.length, name.start);
            return false;
        }

        if (!scope_add(sema, globals, name, false, true))
            return false;
    }

    return true;
}

bool sema_check(Sema *sema, const AstProgram *program) {
    sema->had_error = false;
    sema->error_line = 0;
    sema->error_column = 0;
    sema->error_message[0] = '\0';

    Scope builtins = {0};
    Scope globals = {.parent = &builtins};
    Token print_name = {TOKEN_IDENTIFIER, "print", 5, 0, 0};

    bool ok = scope_add(sema, &builtins, print_name, false, true) &&
              declare_funcs(sema, &builtins, &globals, program);

    for (size_t i = 0; ok && i < program->count; i++)
        ok = resolve_stmt(sema, &globals, program->stmts[i]);

    scope_free(&globals);
    scope_free(&builtins);
    return ok;
}
