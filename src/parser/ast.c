#include <nili/ast.h>

#include <stdlib.h>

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
            break;

        case AST_STMT_ENUM_DECL:
            for (size_t i = 0; i < stmt->as.enum_decl.count; i++) {
                AstVariant *variant = &stmt->as.enum_decl.variants[i];
                for (size_t t = 0; t < variant->count; t++)
                    ast_type_free(variant->types[t]);
                free(variant->types);
            }
            free(stmt->as.enum_decl.variants);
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
            break;

        case AST_STMT_FUNC_DECL:
            for (size_t i = 0; i < stmt->as.func_decl.param_count; i++)
                ast_type_free(stmt->as.func_decl.params[i].type);
            free(stmt->as.func_decl.params);
            ast_type_free(stmt->as.func_decl.return_type);
            ast_stmt_free(stmt->as.func_decl.body);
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
    free(program);
}

static void print_indent(FILE *out, int depth) {
    for (int i = 0; i < depth; i++)
        fputs("  ", out);
}

static void print_token(FILE *out, Token token) {
    fprintf(out, "%.*s", (int)token.length, token.start);
}

static void print_type(FILE *out, const AstType *type) {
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
            fputs(stmt->as.var_decl.is_mutable ? "mut " : "var ", out);
            print_token(out, stmt->as.var_decl.name);
            if (stmt->as.var_decl.has_type) {
                fputs(": ", out);
                print_type(out, stmt->as.var_decl.type);
            }
            fputc('\n', out);
            print_expr(out, stmt->as.var_decl.value, depth + 1);
            break;

        case AST_STMT_ENUM_DECL:
            fputs("enum ", out);
            print_token(out, stmt->as.enum_decl.name);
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
            fputc('\n', out);
            for (size_t i = 0; i < stmt->as.impl.count; i++)
                print_stmt(out, stmt->as.impl.methods[i], depth + 1);
            break;

        case AST_STMT_STRUCT_DECL:
            fputs("struct ", out);
            print_token(out, stmt->as.struct_decl.name);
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
            if (stmt->as.func_decl.is_ikwid)
                fputs("ikwid ", out);
            fputs("func ", out);
            print_token(out, stmt->as.func_decl.name);
            fputc('(', out);
            if (stmt->as.func_decl.has_self)
                fputs(stmt->as.func_decl.self_mutable ? "mut self" : "self", out);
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
            fputs(stmt->as.for_stmt.inclusive ? " in ..=\n" : " in ..\n", out);
            print_expr(out, stmt->as.for_stmt.start, depth + 1);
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
