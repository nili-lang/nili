#ifndef NILI_AST_H
#define NILI_AST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <nili/token.h>
#include <nili/type.h>

typedef struct AstExpr AstExpr;
typedef struct AstStmt AstStmt;
typedef struct AstType AstType;

typedef enum {
    AST_TYPE_NAME,
    AST_TYPE_ARRAY,
    AST_TYPE_SLICE,
    // Name[arg, ...] like Option[int]
    AST_TYPE_GENERIC,
    // &elem or &mut elem, only for parameters
    AST_TYPE_REF,
    // *elem, a raw pointer for c functions
    AST_TYPE_PTR
} AstTypeKind;

// a type as written in the source, sema turns it into a Type
struct AstType {
    AstTypeKind kind;
    // the name, or the `[` of an array
    Token name;
    // arrays and slices
    AstType *elem;
    Token length;
    // generics
    AstType **args;
    size_t arg_count;
    // &mut
    bool is_mut;
    // module.Name for a type from an imported file
    bool has_module;
    Token module;
};

typedef enum {
    AST_EXPR_INT,
    AST_EXPR_FLOAT,
    AST_EXPR_STRING,
    AST_EXPR_CHAR,
    AST_EXPR_BOOL,
    AST_EXPR_IDENT,
    AST_EXPR_UNARY,
    AST_EXPR_BINARY,
    AST_EXPR_CALL,
    AST_EXPR_CAST,
    AST_EXPR_ARRAY,
    AST_EXPR_INDEX,
    AST_EXPR_SLICE,
    AST_EXPR_STRUCT,
    AST_EXPR_FIELD,
    // *value, the value inside a box or behind a reference
    AST_EXPR_DEREF,
    // &place or &mut place
    AST_EXPR_REF,
    // size_of(T) or align_of(T), in bytes
    AST_EXPR_SIZE_OF
} AstExprKind;

typedef struct {
    Token name;
    AstExpr *value;
    // set by sema, the field's position in the declaration
    uint32_t index;
} AstFieldInit;

// the methods every Option and Result has, sema picks them and lowering writes them out
typedef enum {
    AST_HELPER_NONE,
    // is_some, is_none, is_ok and is_err test for one variant
    AST_HELPER_IS,
    AST_HELPER_UNWRAP,
    AST_HELPER_UNWRAP_OR,
    // a method of Vec or Map, or Vec.new, Vec.from and Map.new, told apart by name
    AST_HELPER_VEC,
    AST_HELPER_MAP,
    // read, write and offset of a raw pointer
    AST_HELPER_PTR
} AstHelper;

struct AstExpr {
    AstExprKind kind;
    Type type;
    uint32_t line;
    uint32_t column;

    union {
        struct {
            Token token;
        } literal;

        struct {
            Token name;
            // set by sema for None, which is a variant and not a variable
            bool is_variant;
            // set by sema when this use moves an owned value out of the variable
            bool is_move;
            // set by sema for module.name, which it turns into an ident looked up in that module
            bool has_module;
            Token module;
            // set by sema with has_module, the index of that module
            uint32_t module_index;
        } ident;

        struct {
            AstExpr *operand;
        } deref;

        struct {
            AstExpr *operand;
            bool is_mut;
        } ref;

        struct {
            // size_of or align_of
            Token name;
            AstType *type;
            // set by sema
            Type resolved;
        } size_of;

        struct {
            TokenType op;
            AstExpr *operand;
        } unary;

        struct {
            TokenType op;
            AstExpr *left;
            AstExpr *right;
        } binary;

        struct {
            AstExpr *callee;
            AstExpr **args;
            size_t arg_count;
            // set by sema, the called function or method, null for builtins
            AstStmt *target;
            // set by sema when the call builds an enum variant like Shape.Circle(1.0)
            bool is_variant;
            // the variant built, or the one a helper looks for
            uint32_t variant;
            AstHelper helper;
        } call;

        struct {
            Token target;
            AstExpr *value;
            // set by sema for uint(f), the function whose address it is
            AstStmt *func;
        } cast;

        // [a, b, c], or [value; count] when is_repeat is set
        struct {
            AstExpr **items;
            size_t count;
            bool is_repeat;
            Token repeat_count;
        } array;

        struct {
            AstExpr *base;
            AstExpr *index;
        } index;

        // base[start..end], either end may be left out
        struct {
            AstExpr *base;
            AstExpr *start;
            AstExpr *end;
        } slice;

        // Name { field: value, ... } or module.Name { ... }
        struct {
            bool has_module;
            Token module;
            Token name;
            AstFieldInit *fields;
            size_t count;
        } struct_lit;

        struct {
            AstExpr *base;
            Token name;
            // set by sema, the field index, or the variant for a variant without values like Shape.Empty
            uint32_t index;
            bool is_variant;
            // set by sema when the field is moved out, which takes the whole variable
            bool is_move;
        } field;
    } as;
};

typedef struct {
    Token name;
    AstType *type;
    // set by sema
    Type resolved_type;
    // set by sema, a str the function stores or returns, so callers cannot lend a String
    bool kept;
} AstParam;

typedef struct {
    Token name;
    AstType *type;
} AstField;

typedef struct {
    Token name;
    AstType **types;
    size_t count;
} AstVariant;

// Enum.Variant(a, b) => { ... }, Variant(a, b) => { ... } or _ => { ... }
typedef struct {
    bool is_wildcard;
    bool has_enum_name;
    // module.Enum.Variant
    bool has_module;
    Token module;
    Token enum_name;
    Token variant;
    // `_` in here skips that value
    Token *bindings;
    size_t binding_count;
    AstStmt *body;
    // set by sema
    uint32_t variant_index;
} AstMatchArm;

typedef enum {
    AST_STMT_VAR_DECL,
    AST_STMT_FUNC_DECL,
    AST_STMT_STRUCT_DECL,
    AST_STMT_IMPL,
    AST_STMT_ENUM_DECL,
    AST_STMT_MATCH,
    // runs its statement when the enclosing block is left, newest first
    AST_STMT_DEFER,
    // ikwid { ... }, the unchecked things are allowed inside
    AST_STMT_IKWID,
    // import a.b; makes the file a/b.nili usable as b
    AST_STMT_IMPORT,
    AST_STMT_IF,
    AST_STMT_WHILE,
    AST_STMT_FOR,
    AST_STMT_BREAK,
    AST_STMT_CONTINUE,
    AST_STMT_ASSIGN,
    AST_STMT_RETURN,
    AST_STMT_EXPR,
    AST_STMT_BLOCK
} AstStmtKind;

struct AstStmt {
    AstStmtKind kind;
    uint32_t line;
    uint32_t column;
    // the file it is in, an index into the program's modules
    uint32_t module;

    union {
        struct {
            bool is_mutable;
            bool has_type;
            // a global other files can read as module.name
            bool is_pub;
            // set by sema, the parser cant tell a declaration from an assignment
            bool is_assignment;
            Token name;
            AstType *type;
            // name: T align(4096) = value, the number token, length 0 without one
            Token align;
            AstExpr *value;
            // set by sema, the declared type or the one taken from the value
            Type resolved_type;
        } var_decl;

        struct {
            bool is_ikwid;
            bool has_return_type;
            bool is_pub;
            // extern func f(...); is a c function, it has no body
            bool is_extern;
            // func name[T, U](...), a template that sema copies once per set of types
            Token *type_params;
            size_t type_param_count;
            // methods only: `self` takes a copy, `mut self` the caller's value, `&self` only looks at it
            bool has_self;
            bool self_mutable;
            bool self_ref;
            Token self_name;
            Token name;
            AstParam *params;
            size_t param_count;
            AstType *return_type;
            AstStmt *body;
            // set by sema, void when there is no return type
            Type resolved_return;
            // set by sema: functions and methods are numbered in source order, and the struct of a method
            uint32_t id;
            Type owner;
        } func_decl;

        struct {
            Token name;
            // impl Name[T] { ... } on a generic type
            Token *type_params;
            size_t type_param_count;
            AstStmt **methods;
            size_t count;
        } impl;

        struct {
            bool is_pub;
            Token name;
            Token *type_params;
            size_t type_param_count;
            AstVariant *variants;
            size_t count;
        } enum_decl;

        struct {
            AstExpr *value;
            AstMatchArm *arms;
            size_t count;
            // set by sema when value is a & reference, the arms then look inside without taking anything
            bool by_ref;
        } match;

        struct {
            bool is_pub;
            Token name;
            Token *type_params;
            size_t type_param_count;
            AstField *fields;
            size_t count;
            // struct Name packed { }, no padding between the fields
            bool is_packed;
        } struct_decl;

        struct {
            AstExpr *condition;
            AstStmt *then_branch;
            AstStmt *else_branch;
        } if_stmt;

        struct {
            AstExpr *condition;
            AstStmt *body;
        } while_stmt;

        struct {
            Token var;
            AstExpr *start;
            AstExpr *end;
            bool inclusive;
            AstStmt *body;
        } for_stmt;

        struct {
            // TOKEN_EQUAL or one of the compound tokens like TOKEN_PLUS_EQUAL
            TokenType op;
            AstExpr *target;
            AstExpr *value;
        } assign;

        struct {
            AstExpr *value;
        } ret;

        struct {
            AstStmt *body;
        } defer;

        struct {
            AstStmt *body;
        } ikwid;

        struct {
            Token *path;
            size_t count;
            // set by the driver, the imported module
            uint32_t module;
        } import;

        struct {
            AstExpr *expr;
        } expr;

        struct {
            AstStmt **stmts;
            size_t count;
        } block;
    } as;
};

// one source file. the main file is module 0, its name is empty
typedef struct {
    Token name;
    const char *path;
} AstModule;

typedef struct {
    AstStmt **stmts;
    size_t count;
    // the driver fills these in when it puts several files together, a lone file has none
    AstModule *modules;
    size_t module_count;
} AstProgram;

void ast_type_free(AstType *type);
void ast_expr_free(AstExpr *expr);
void ast_stmt_free(AstStmt *stmt);
void ast_program_free(AstProgram *program);

// a deep copy, null when out of memory. tokens still point into the same source
AstType *ast_type_clone(const AstType *type);
AstExpr *ast_expr_clone(const AstExpr *expr);
AstStmt *ast_stmt_clone(const AstStmt *stmt);

void ast_program_print(FILE *out, const AstProgram *program);

#endif
