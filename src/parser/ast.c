#include <nili/ast.h>

#include <stdlib.h>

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

        case AST_EXPR_INT:
        case AST_EXPR_FLOAT:
        case AST_EXPR_STRING:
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
            ast_expr_free(stmt->as.var_decl.value);
            break;

        case AST_STMT_FUNC_DECL:
            free(stmt->as.func_decl.params);
            ast_stmt_free(stmt->as.func_decl.body);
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
