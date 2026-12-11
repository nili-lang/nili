#include <nili/ast.h>

#include <stdlib.h>
#include <string.h>

void ast_type_free(AstType *type) {
    if (!type)
        return;

    ast_type_free(type->elem);
    for (size_t i = 0; i < type->arg_count; i++)
        ast_type_free(type->args[i]);
    free(type->args);
    free(type);
}

void ast_expr_free(AstExpr *expr) {
    if (!expr)
        return;

    switch (expr->kind) {
        case AST_EXPR_UNARY:
            ast_expr_free(expr->as.unary.operand);
            break;

        case AST_EXPR_BINARY:
            ast_expr_free(expr->as.binary.left);
            ast_expr_free(expr->as.binary.right);
            break;

        case AST_EXPR_CALL:
            ast_expr_free(expr->as.call.callee);
            for (size_t i = 0; i < expr->as.call.arg_count; i++)
                ast_expr_free(expr->as.call.args[i]);
            free(expr->as.call.args);
            break;

        case AST_EXPR_CAST:
            ast_expr_free(expr->as.cast.value);
            break;

        case AST_EXPR_SIZE_OF:
            ast_type_free(expr->as.size_of.type);
            break;

        case AST_EXPR_ARRAY:
            for (size_t i = 0; i < expr->as.array.count; i++)
                ast_expr_free(expr->as.array.items[i]);
            free(expr->as.array.items);
            break;

        case AST_EXPR_INDEX:
            ast_expr_free(expr->as.index.base);
            ast_expr_free(expr->as.index.index);
            break;

        case AST_EXPR_SLICE:
            ast_expr_free(expr->as.slice.base);
            ast_expr_free(expr->as.slice.start);
            ast_expr_free(expr->as.slice.end);
            break;

        case AST_EXPR_STRUCT:
            for (size_t i = 0; i < expr->as.struct_lit.count; i++)
                ast_expr_free(expr->as.struct_lit.fields[i].value);
            free(expr->as.struct_lit.fields);
            break;

        case AST_EXPR_FIELD:
            ast_expr_free(expr->as.field.base);
            break;

        case AST_EXPR_DEREF:
            ast_expr_free(expr->as.deref.operand);
            break;

        case AST_EXPR_REF:
            ast_expr_free(expr->as.ref.operand);
            break;

        case AST_EXPR_INT:
        case AST_EXPR_FLOAT:
        case AST_EXPR_STRING:
        case AST_EXPR_CHAR:
        case AST_EXPR_BOOL:
        case AST_EXPR_IDENT:
            break;
    }

    free(expr);
}

void ast_stmt_free(AstStmt *stmt) {
    if (!stmt)
        return;

    switch (stmt->kind) {
        case AST_STMT_VAR_DECL:
            ast_type_free(stmt->as.var_decl.type);
            ast_expr_free(stmt->as.var_decl.value);
            break;

        case AST_STMT_IMPL:
            for (size_t i = 0; i < stmt->as.impl.count; i++)
                ast_stmt_free(stmt->as.impl.methods[i]);
            free(stmt->as.impl.methods);
            free(stmt->as.impl.type_params);
            break;

        case AST_STMT_ENUM_DECL:
            for (size_t i = 0; i < stmt->as.enum_decl.count; i++) {
                AstVariant *variant = &stmt->as.enum_decl.variants[i];
                for (size_t t = 0; t < variant->count; t++)
                    ast_type_free(variant->types[t]);
                free(variant->types);
            }
            free(stmt->as.enum_decl.variants);
            free(stmt->as.enum_decl.type_params);
            break;

        case AST_STMT_MATCH:
            ast_expr_free(stmt->as.match.value);
            for (size_t i = 0; i < stmt->as.match.count; i++) {
                free(stmt->as.match.arms[i].bindings);
                ast_stmt_free(stmt->as.match.arms[i].body);
            }
            free(stmt->as.match.arms);
            break;

        case AST_STMT_STRUCT_DECL:
            for (size_t i = 0; i < stmt->as.struct_decl.count; i++)
                ast_type_free(stmt->as.struct_decl.fields[i].type);
            free(stmt->as.struct_decl.fields);
            free(stmt->as.struct_decl.type_params);
            break;

        case AST_STMT_FUNC_DECL:
            for (size_t i = 0; i < stmt->as.func_decl.param_count; i++)
                ast_type_free(stmt->as.func_decl.params[i].type);
            free(stmt->as.func_decl.params);
            ast_type_free(stmt->as.func_decl.return_type);
            ast_stmt_free(stmt->as.func_decl.body);
            free(stmt->as.func_decl.type_params);
            break;

        case AST_STMT_IF:
            ast_expr_free(stmt->as.if_stmt.condition);
            ast_stmt_free(stmt->as.if_stmt.then_branch);
            ast_stmt_free(stmt->as.if_stmt.else_branch);
            break;

        case AST_STMT_WHILE:
            ast_expr_free(stmt->as.while_stmt.condition);
            ast_stmt_free(stmt->as.while_stmt.body);
            break;

        case AST_STMT_FOR:
            ast_expr_free(stmt->as.for_stmt.start);
            ast_expr_free(stmt->as.for_stmt.end);
            ast_stmt_free(stmt->as.for_stmt.body);
            break;

        case AST_STMT_BREAK:
        case AST_STMT_CONTINUE:
            break;

        case AST_STMT_DEFER:
            ast_stmt_free(stmt->as.defer.body);
            break;

        case AST_STMT_IKWID:
            ast_stmt_free(stmt->as.ikwid.body);
            break;

        case AST_STMT_IMPORT:
            free(stmt->as.import.path);
            break;

        case AST_STMT_ASSIGN:
            ast_expr_free(stmt->as.assign.target);
            ast_expr_free(stmt->as.assign.value);
            break;

        case AST_STMT_RETURN:
            ast_expr_free(stmt->as.ret.value);
            break;

        case AST_STMT_EXPR:
            ast_expr_free(stmt->as.expr.expr);
            break;

        case AST_STMT_BLOCK:
            for (size_t i = 0; i < stmt->as.block.count; i++)
                ast_stmt_free(stmt->as.block.stmts[i]);
            free(stmt->as.block.stmts);
            break;
    }

    free(stmt);
}

void ast_program_free(AstProgram *program) {
    if (!program)
        return;

    for (size_t i = 0; i < program->count; i++)
        ast_stmt_free(program->stmts[i]);

    free(program->stmts);
    free(program->modules);
    free(program);
}

// copies count items of size bytes, a null or empty source stays null
static bool copy_array(const void *source, size_t count, size_t size, void **out) {
    *out = NULL;
    if (!source || count == 0)
        return true;
    *out = malloc(count * size);
    if (*out)
        memcpy(*out, source, count * size);
    return *out != NULL;
}

// every owned pointer in a copy starts out null, so a failed clone frees only what it made
AstType *ast_type_clone(const AstType *type) {
    if (!type)
        return NULL;

    AstType *copy = malloc(sizeof(AstType));
    if (!copy)
        return NULL;
    *copy = *type;
    copy->elem = NULL;
    copy->args = NULL;
    copy->arg_count = 0;

    bool ok = !type->elem || (copy->elem = ast_type_clone(type->elem));
    if (ok && type->arg_count > 0)
        ok = (copy->args = calloc(type->arg_count, sizeof(AstType *))) != NULL;
    for (size_t i = 0; ok && i < type->arg_count; i++) {
        ok = (copy->args[i] = ast_type_clone(type->args[i])) != NULL;
        copy->arg_count = i + 1;
    }

    if (!ok) {
        ast_type_free(copy);
        return NULL;
    }
    return copy;
}

static bool clone_exprs(AstExpr *const *items, size_t count, AstExpr ***out) {
    *out = NULL;
    if (count == 0)
        return true;
    if (!(*out = calloc(count, sizeof(AstExpr *))))
        return false;

    for (size_t i = 0; i < count; i++) {
        if (!((*out)[i] = ast_expr_clone(items[i]))) {
            for (size_t j = 0; j < i; j++)
                ast_expr_free((*out)[j]);
            free(*out);
            *out = NULL;
            return false;
        }
    }
    return true;
}

// clones an optional child, only a child that was there and could not be copied fails
static bool clone_type_child(const AstType *type, AstType **out);
static bool clone_child(const AstExpr *expr, AstExpr **out) {
    *out = ast_expr_clone(expr);
    return !expr || *out;
}

AstExpr *ast_expr_clone(const AstExpr *expr) {
    if (!expr)
        return NULL;

    AstExpr *copy = malloc(sizeof(AstExpr));
    if (!copy)
        return NULL;
    *copy = *expr;

    bool ok = true;
    switch (expr->kind) {
        case AST_EXPR_UNARY:
            ok = clone_child(expr->as.unary.operand, &copy->as.unary.operand);
            break;

        case AST_EXPR_BINARY:
            copy->as.binary.right = NULL;
            ok = clone_child(expr->as.binary.left, &copy->as.binary.left) &&
                 clone_child(expr->as.binary.right, &copy->as.binary.right);
            break;

        case AST_EXPR_CALL:
            copy->as.call.args = NULL;
            copy->as.call.arg_count = 0;
            ok = clone_child(expr->as.call.callee, &copy->as.call.callee) &&
                 clone_exprs(expr->as.call.args, expr->as.call.arg_count, &copy->as.call.args);
            if (ok)
                copy->as.call.arg_count = expr->as.call.arg_count;
            break;

        case AST_EXPR_CAST:
            ok = clone_child(expr->as.cast.value, &copy->as.cast.value);
            break;

        case AST_EXPR_SIZE_OF:
            ok = clone_type_child(expr->as.size_of.type, &copy->as.size_of.type);
            break;

        case AST_EXPR_ARRAY:
            copy->as.array.count = 0;
            ok = clone_exprs(expr->as.array.items, expr->as.array.count, &copy->as.array.items);
            if (ok)
                copy->as.array.count = expr->as.array.count;
            break;

        case AST_EXPR_INDEX:
            copy->as.index.index = NULL;
            ok = clone_child(expr->as.index.base, &copy->as.index.base) &&
                 clone_child(expr->as.index.index, &copy->as.index.index);
            break;

        case AST_EXPR_SLICE:
            copy->as.slice.start = NULL;
            copy->as.slice.end = NULL;
            ok = clone_child(expr->as.slice.base, &copy->as.slice.base) &&
                 clone_child(expr->as.slice.start, &copy->as.slice.start) &&
                 clone_child(expr->as.slice.end, &copy->as.slice.end);
            break;

        case AST_EXPR_STRUCT: {
            size_t count = expr->as.struct_lit.count;
            copy->as.struct_lit.count = 0;
            ok = copy_array(expr->as.struct_lit.fields, count, sizeof(AstFieldInit), (void **)&copy->as.struct_lit.fields);
            for (size_t i = 0; ok && i < count; i++) {
                ok = clone_child(expr->as.struct_lit.fields[i].value, &copy->as.struct_lit.fields[i].value);
                copy->as.struct_lit.count = ok ? i + 1 : i;
            }
            break;
        }

        case AST_EXPR_FIELD:
            ok = clone_child(expr->as.field.base, &copy->as.field.base);
            break;

        case AST_EXPR_DEREF:
            ok = clone_child(expr->as.deref.operand, &copy->as.deref.operand);
            break;

        case AST_EXPR_REF:
            ok = clone_child(expr->as.ref.operand, &copy->as.ref.operand);
            break;

        case AST_EXPR_INT:
        case AST_EXPR_FLOAT:
        case AST_EXPR_STRING:
        case AST_EXPR_CHAR:
        case AST_EXPR_BOOL:
        case AST_EXPR_IDENT:
            break;
    }

    if (!ok) {
        ast_expr_free(copy);
        return NULL;
    }
    return copy;
}

static bool clone_type_child(const AstType *type, AstType **out) {
    *out = ast_type_clone(type);
    return !type || *out;
}

static bool clone_stmt_child(const AstStmt *stmt, AstStmt **out) {
    *out = ast_stmt_clone(stmt);
    return !stmt || *out;
}

static bool clone_stmts(AstStmt *const *items, size_t count, AstStmt ***out, size_t *out_count) {
    *out = NULL;
    *out_count = 0;
    if (count == 0)
        return true;
    if (!(*out = calloc(count, sizeof(AstStmt *))))
        return false;

    for (size_t i = 0; i < count; i++) {
        if (!((*out)[i] = ast_stmt_clone(items[i])))
            return false;
        *out_count = i + 1;
    }
    return true;
}

AstStmt *ast_stmt_clone(const AstStmt *stmt) {
    if (!stmt)
        return NULL;

    AstStmt *copy = malloc(sizeof(AstStmt));
    if (!copy)
        return NULL;
    *copy = *stmt;

    bool ok = true;
    switch (stmt->kind) {
        case AST_STMT_VAR_DECL:
            copy->as.var_decl.value = NULL;
            ok = clone_type_child(stmt->as.var_decl.type, &copy->as.var_decl.type) &&
                 clone_child(stmt->as.var_decl.value, &copy->as.var_decl.value);
            break;

        case AST_STMT_FUNC_DECL: {
            size_t count = stmt->as.func_decl.param_count;
            copy->as.func_decl.param_count = 0;
            copy->as.func_decl.return_type = NULL;
            copy->as.func_decl.body = NULL;
            copy->as.func_decl.type_params = NULL;
            ok = copy_array(stmt->as.func_decl.params, count, sizeof(AstParam), (void **)&copy->as.func_decl.params);
            for (size_t i = 0; ok && i < count; i++) {
                ok = clone_type_child(stmt->as.func_decl.params[i].type, &copy->as.func_decl.params[i].type);
                copy->as.func_decl.param_count = ok ? i + 1 : i;
            }
            ok = ok && copy_array(stmt->as.func_decl.type_params, stmt->as.func_decl.type_param_count, sizeof(Token),
                                  (void **)&copy->as.func_decl.type_params) &&
                 clone_type_child(stmt->as.func_decl.return_type, &copy->as.func_decl.return_type) &&
                 clone_stmt_child(stmt->as.func_decl.body, &copy->as.func_decl.body);
            break;
        }

        case AST_STMT_MATCH: {
            size_t count = stmt->as.match.count;
            copy->as.match.count = 0;
            copy->as.match.arms = NULL;
            ok = clone_child(stmt->as.match.value, &copy->as.match.value) &&
                 copy_array(stmt->as.match.arms, count, sizeof(AstMatchArm), (void **)&copy->as.match.arms);
            for (size_t i = 0; ok && i < count; i++) {
                AstMatchArm *arm = &copy->as.match.arms[i];
                arm->body = NULL;
                ok = copy_array(stmt->as.match.arms[i].bindings, arm->binding_count, sizeof(Token),
                                (void **)&arm->bindings);
                copy->as.match.count = i + 1;
                ok = ok && clone_stmt_child(stmt->as.match.arms[i].body, &arm->body);
            }
            break;
        }

        case AST_STMT_IF:
            copy->as.if_stmt.then_branch = NULL;
            copy->as.if_stmt.else_branch = NULL;
            ok = clone_child(stmt->as.if_stmt.condition, &copy->as.if_stmt.condition) &&
                 clone_stmt_child(stmt->as.if_stmt.then_branch, &copy->as.if_stmt.then_branch) &&
                 clone_stmt_child(stmt->as.if_stmt.else_branch, &copy->as.if_stmt.else_branch);
            break;

        case AST_STMT_WHILE:
            copy->as.while_stmt.body = NULL;
            ok = clone_child(stmt->as.while_stmt.condition, &copy->as.while_stmt.condition) &&
                 clone_stmt_child(stmt->as.while_stmt.body, &copy->as.while_stmt.body);
            break;

        case AST_STMT_FOR:
            copy->as.for_stmt.end = NULL;
            copy->as.for_stmt.body = NULL;
            ok = clone_child(stmt->as.for_stmt.start, &copy->as.for_stmt.start) &&
                 clone_child(stmt->as.for_stmt.end, &copy->as.for_stmt.end) &&
                 clone_stmt_child(stmt->as.for_stmt.body, &copy->as.for_stmt.body);
            break;

        case AST_STMT_DEFER:
            ok = clone_stmt_child(stmt->as.defer.body, &copy->as.defer.body);
            break;

        case AST_STMT_IKWID:
            ok = clone_stmt_child(stmt->as.ikwid.body, &copy->as.ikwid.body);
            break;

        case AST_STMT_ASSIGN:
            copy->as.assign.value = NULL;
            ok = clone_child(stmt->as.assign.target, &copy->as.assign.target) &&
                 clone_child(stmt->as.assign.value, &copy->as.assign.value);
            break;

        case AST_STMT_RETURN:
            ok = clone_child(stmt->as.ret.value, &copy->as.ret.value);
            break;

        case AST_STMT_EXPR:
            ok = clone_child(stmt->as.expr.expr, &copy->as.expr.expr);
            break;

        case AST_STMT_BLOCK:
            ok = clone_stmts(stmt->as.block.stmts, stmt->as.block.count, &copy->as.block.stmts, &copy->as.block.count);
            break;

        case AST_STMT_BREAK:
        case AST_STMT_CONTINUE:
            break;

        // declarations only live at the top level, which is never copied
        case AST_STMT_STRUCT_DECL:
        case AST_STMT_ENUM_DECL:
        case AST_STMT_IMPL:
        case AST_STMT_IMPORT:
            free(copy);
            return NULL;
    }

    if (!ok) {
        ast_stmt_free(copy);
        return NULL;
    }
    return copy;
}

static void print_indent(FILE *out, int depth) {
    for (int i = 0; i < depth; i++)
        fputs("  ", out);
}

static void print_token(FILE *out, Token token) {
    fprintf(out, "%.*s", (int)token.length, token.start);
}

static void print_type_params(FILE *out, const Token *params, size_t count) {
    for (size_t i = 0; i < count; i++) {
        fputs(i == 0 ? "[" : ", ", out);
        print_token(out, params[i]);
    }
    if (count > 0)
        fputs("]", out);
}

// module. in front of a name from an imported file
static void print_module(FILE *out, bool has_module, Token module) {
    if (has_module) {
        print_token(out, module);
        fputc('.', out);
    }
}

static void print_type(FILE *out, const AstType *type) {
    print_module(out, type->has_module, type->module);
    switch (type->kind) {
        case AST_TYPE_NAME:
            print_token(out, type->name);
            break;
        case AST_TYPE_ARRAY:
            fputc('[', out);
            print_type(out, type->elem);
            fputs("; ", out);
            print_token(out, type->length);
            fputc(']', out);
            break;
        case AST_TYPE_SLICE:
            fputs("[]", out);
            print_type(out, type->elem);
            break;
        case AST_TYPE_REF:
            fputs(type->is_mut ? "&mut " : "&", out);
            print_type(out, type->elem);
            break;
        case AST_TYPE_PTR:
            fputc('*', out);
            print_type(out, type->elem);
            break;
        case AST_TYPE_GENERIC:
            print_token(out, type->name);
            for (size_t i = 0; i < type->arg_count; i++) {
                fputs(i == 0 ? "[" : ", ", out);
                print_type(out, type->args[i]);
            }
            fputc(']', out);
            break;
    }
}

static void print_expr(FILE *out, const AstExpr *expr, int depth) {
    print_indent(out, depth);

    switch (expr->kind) {
        case AST_EXPR_INT:
        case AST_EXPR_FLOAT:
        case AST_EXPR_STRING:
        case AST_EXPR_CHAR:
        case AST_EXPR_BOOL:
            fputs("literal ", out);
            print_token(out, expr->as.literal.token);
            fputc('\n', out);
            break;

        case AST_EXPR_IDENT:
            fputs("ident ", out);
            print_token(out, expr->as.ident.name);
            fputc('\n', out);
            break;

        case AST_EXPR_UNARY:
            fprintf(out, "unary %s\n", token_type_name(expr->as.unary.op));
            print_expr(out, expr->as.unary.operand, depth + 1);
            break;

        case AST_EXPR_BINARY:
            fprintf(out, "binary %s\n", token_type_name(expr->as.binary.op));
            print_expr(out, expr->as.binary.left, depth + 1);
            print_expr(out, expr->as.binary.right, depth + 1);
            break;

        case AST_EXPR_SIZE_OF:
            print_token(out, expr->as.size_of.name);
            fputc(' ', out);
            print_type(out, expr->as.size_of.type);
            fputc('\n', out);
            break;

        case AST_EXPR_CAST:
            fputs("cast ", out);
            print_token(out, expr->as.cast.target);
            fputc('\n', out);
            print_expr(out, expr->as.cast.value, depth + 1);
            break;

        case AST_EXPR_ARRAY:
            if (expr->as.array.is_repeat) {
                fputs("array repeat ", out);
                print_token(out, expr->as.array.repeat_count);
                fputc('\n', out);
            } else {
                fputs("array\n", out);
            }
            for (size_t i = 0; i < expr->as.array.count; i++)
                print_expr(out, expr->as.array.items[i], depth + 1);
            break;

        case AST_EXPR_INDEX:
            fputs("index\n", out);
            print_expr(out, expr->as.index.base, depth + 1);
            print_expr(out, expr->as.index.index, depth + 1);
            break;

        case AST_EXPR_SLICE:
            fprintf(out, "slice%s%s\n", expr->as.slice.start ? "" : " from start", expr->as.slice.end ? "" : " to end");
            print_expr(out, expr->as.slice.base, depth + 1);
            if (expr->as.slice.start)
                print_expr(out, expr->as.slice.start, depth + 1);
            if (expr->as.slice.end)
                print_expr(out, expr->as.slice.end, depth + 1);
            break;

        case AST_EXPR_STRUCT:
            fputs("struct ", out);
            print_module(out, expr->as.struct_lit.has_module, expr->as.struct_lit.module);
            print_token(out, expr->as.struct_lit.name);
            fputc('\n', out);
            for (size_t i = 0; i < expr->as.struct_lit.count; i++) {
                print_indent(out, depth + 1);
                print_token(out, expr->as.struct_lit.fields[i].name);
                fputs(":\n", out);
                print_expr(out, expr->as.struct_lit.fields[i].value, depth + 2);
            }
            break;

        case AST_EXPR_DEREF:
            fputs("deref\n", out);
            print_expr(out, expr->as.deref.operand, depth + 1);
            break;

        case AST_EXPR_REF:
            fputs(expr->as.ref.is_mut ? "ref mut\n" : "ref\n", out);
            print_expr(out, expr->as.ref.operand, depth + 1);
            break;

        case AST_EXPR_FIELD:
            fputs("field ", out);
            print_token(out, expr->as.field.name);
            fputc('\n', out);
            print_expr(out, expr->as.field.base, depth + 1);
            break;

        case AST_EXPR_CALL:
            fputs("call\n", out);
            print_expr(out, expr->as.call.callee, depth + 1);
            for (size_t i = 0; i < expr->as.call.arg_count; i++)
                print_expr(out, expr->as.call.args[i], depth + 1);
            break;
    }
}

static void print_stmt(FILE *out, const AstStmt *stmt, int depth) {
    print_indent(out, depth);

    switch (stmt->kind) {
        case AST_STMT_VAR_DECL:
            if (stmt->as.var_decl.is_pub)
                fputs("pub ", out);
            fputs(stmt->as.var_decl.is_mutable ? "mut " : "var ", out);
            print_token(out, stmt->as.var_decl.name);
            if (stmt->as.var_decl.has_type) {
                fputs(": ", out);
                print_type(out, stmt->as.var_decl.type);
            }
            if (stmt->as.var_decl.align.length > 0) {
                fputs(" align ", out);
                print_token(out, stmt->as.var_decl.align);
            }
            fputc('\n', out);
            print_expr(out, stmt->as.var_decl.value, depth + 1);
            break;

        case AST_STMT_ENUM_DECL:
            fputs(stmt->as.enum_decl.is_pub ? "pub enum " : "enum ", out);
            print_token(out, stmt->as.enum_decl.name);
            print_type_params(out, stmt->as.enum_decl.type_params, stmt->as.enum_decl.type_param_count);
            fputc('\n', out);
            for (size_t i = 0; i < stmt->as.enum_decl.count; i++) {
                AstVariant *variant = &stmt->as.enum_decl.variants[i];
                print_indent(out, depth + 1);
                print_token(out, variant->name);
                for (size_t t = 0; t < variant->count; t++) {
                    fputs(t == 0 ? "(" : ", ", out);
                    print_type(out, variant->types[t]);
                }
                fputs(variant->count > 0 ? ")\n" : "\n", out);
            }
            break;

        case AST_STMT_MATCH:
            fputs("match\n", out);
            print_expr(out, stmt->as.match.value, depth + 1);
            for (size_t i = 0; i < stmt->as.match.count; i++) {
                AstMatchArm *arm = &stmt->as.match.arms[i];
                print_indent(out, depth + 1);
                if (arm->is_wildcard) {
                    fputs("_", out);
                } else {
                    print_module(out, arm->has_module, arm->module);
                    if (arm->has_enum_name) {
                        print_token(out, arm->enum_name);
                        fputc('.', out);
                    }
                    print_token(out, arm->variant);
                    for (size_t b = 0; b < arm->binding_count; b++) {
                        fputs(b == 0 ? "(" : ", ", out);
                        print_token(out, arm->bindings[b]);
                    }
                    if (arm->binding_count > 0)
                        fputc(')', out);
                }
                fputs(" =>\n", out);
                print_stmt(out, arm->body, depth + 2);
            }
            break;

        case AST_STMT_IMPL:
            fputs("impl ", out);
            print_token(out, stmt->as.impl.name);
            print_type_params(out, stmt->as.impl.type_params, stmt->as.impl.type_param_count);
            fputc('\n', out);
            for (size_t i = 0; i < stmt->as.impl.count; i++)
                print_stmt(out, stmt->as.impl.methods[i], depth + 1);
            break;

        case AST_STMT_STRUCT_DECL:
            fputs(stmt->as.struct_decl.is_pub ? "pub struct " : "struct ", out);
            print_token(out, stmt->as.struct_decl.name);
            print_type_params(out, stmt->as.struct_decl.type_params, stmt->as.struct_decl.type_param_count);
            if (stmt->as.struct_decl.is_packed)
                fputs(" packed", out);
            fputc('\n', out);
            for (size_t i = 0; i < stmt->as.struct_decl.count; i++) {
                print_indent(out, depth + 1);
                print_token(out, stmt->as.struct_decl.fields[i].name);
                fputs(": ", out);
                print_type(out, stmt->as.struct_decl.fields[i].type);
                fputc('\n', out);
            }
            break;

        case AST_STMT_FUNC_DECL:
            if (stmt->as.func_decl.is_pub)
                fputs("pub ", out);
            if (stmt->as.func_decl.is_extern)
                fputs("extern ", out);
            if (stmt->as.func_decl.is_ikwid)
                fputs("ikwid ", out);
            fputs("func ", out);
            print_token(out, stmt->as.func_decl.name);
            print_type_params(out, stmt->as.func_decl.type_params, stmt->as.func_decl.type_param_count);
            fputc('(', out);
            if (stmt->as.func_decl.has_self)
                fputs(stmt->as.func_decl.self_ref ? "&self" : stmt->as.func_decl.self_mutable ? "mut self" : "self", out);
            for (size_t i = 0; i < stmt->as.func_decl.param_count; i++) {
                if (i > 0 || stmt->as.func_decl.has_self)
                    fputs(", ", out);
                print_token(out, stmt->as.func_decl.params[i].name);
                fputs(": ", out);
                print_type(out, stmt->as.func_decl.params[i].type);
            }
            fputc(')', out);
            if (stmt->as.func_decl.has_return_type) {
                fputs(" -> ", out);
                print_type(out, stmt->as.func_decl.return_type);
            }
            fputc('\n', out);
            // an extern func has no body
            if (stmt->as.func_decl.body)
                print_stmt(out, stmt->as.func_decl.body, depth + 1);
            break;

        case AST_STMT_IF:
            fputs("if\n", out);
            print_expr(out, stmt->as.if_stmt.condition, depth + 1);
            print_stmt(out, stmt->as.if_stmt.then_branch, depth + 1);
            if (stmt->as.if_stmt.else_branch) {
                print_indent(out, depth);
                fputs("else\n", out);
                print_stmt(out, stmt->as.if_stmt.else_branch, depth + 1);
            }
            break;

        case AST_STMT_WHILE:
            fputs("while\n", out);
            print_expr(out, stmt->as.while_stmt.condition, depth + 1);
            print_stmt(out, stmt->as.while_stmt.body, depth + 1);
            break;

        case AST_STMT_FOR:
            fputs("for ", out);
            print_token(out, stmt->as.for_stmt.var);
            fputs(!stmt->as.for_stmt.end ? " in\n" : stmt->as.for_stmt.inclusive ? " in ..=\n" : " in ..\n", out);
            print_expr(out, stmt->as.for_stmt.start, depth + 1);
            if (stmt->as.for_stmt.end)
                print_expr(out, stmt->as.for_stmt.end, depth + 1);
            print_stmt(out, stmt->as.for_stmt.body, depth + 1);
            break;

        case AST_STMT_BREAK:
            fputs("break\n", out);
            break;

        case AST_STMT_CONTINUE:
            fputs("continue\n", out);
            break;

        case AST_STMT_DEFER:
            fputs("defer\n", out);
            print_stmt(out, stmt->as.defer.body, depth + 1);
            break;

        case AST_STMT_IKWID:
            fputs("ikwid\n", out);
            print_stmt(out, stmt->as.ikwid.body, depth + 1);
            break;

        case AST_STMT_IMPORT:
            fputs("import ", out);
            for (size_t i = 0; i < stmt->as.import.count; i++) {
                if (i > 0)
                    fputc('.', out);
                print_token(out, stmt->as.import.path[i]);
            }
            fputc('\n', out);
            break;

        case AST_STMT_ASSIGN:
            fprintf(out, "assign %s\n", token_type_name(stmt->as.assign.op));
            print_expr(out, stmt->as.assign.target, depth + 1);
            print_expr(out, stmt->as.assign.value, depth + 1);
            break;

        case AST_STMT_RETURN:
            fputs("return\n", out);
            if (stmt->as.ret.value)
                print_expr(out, stmt->as.ret.value, depth + 1);
            break;

        case AST_STMT_EXPR:
            fputs("expr\n", out);
            print_expr(out, stmt->as.expr.expr, depth + 1);
            break;

        case AST_STMT_BLOCK:
            fputs("block\n", out);
            for (size_t i = 0; i < stmt->as.block.count; i++)
                print_stmt(out, stmt->as.block.stmts[i], depth + 1);
            break;
    }
}

void ast_program_print(FILE *out, const AstProgram *program) {
    for (size_t i = 0; i < program->count; i++)
        print_stmt(out, program->stmts[i], 0);
}
