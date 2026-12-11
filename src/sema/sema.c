#include <nili/lexer.h>
#include <nili/sema.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Token name;
    bool is_mutable;
    bool is_variadic;
    // len, box, abs, min and max take any type, so their arguments are checked by hand
    bool is_len;
    bool is_box;
    bool is_math;
    bool is_to_string;
    // an owned value was moved out and the variable cannot be used until it is assigned again
    bool moved;
    // a defer reads it when the block ends, so it cannot be moved away before that
    bool deferred;
    bool is_global;
    // a struct name, type holds the struct
    bool is_type;
    // other files can use it as module.name
    bool is_pub;
    // methods have the struct they belong to as owner and are only found through it
    Type owner;
    bool has_self;
    bool self_mutable;
    bool self_ref;
    // the declaration of a user function or method
    AstStmt *decl;
    // a generic function, struct or enum, copies are made from this declaration
    AstStmt *generic;
    Type type;
    Type return_type;
    Type *param_types;
    size_t param_count;
    // a str parameter, set when the function keeps it
    bool *kept;
    // mut self: the caller's value, it can be changed but not moved away
    bool lent;
    // parameters, loop variables and match bindings never change, the help for them says so
    bool is_param;
} Symbol;

typedef struct Scope Scope;

struct Scope {
    Scope *parent;
    Symbol *symbols;
    size_t count;
    size_t capacity;
};

static void set_error(Sema *sema, uint32_t line, uint32_t column, const char *format, ...) {
    sema->recorded = false;
    if (sema->had_error)
        return;

    sema->had_error = true;
    if (sema->error_count == SEMA_MAX_ERRORS)
        return;

    sema->recorded = true;
    SemaError *error = &sema->errors[sema->error_count++];
    *error = (SemaError){.line = line, .column = column, .module = sema->module};
    va_list args;
    va_start(args, format);
    vsnprintf(error->message, sizeof(error->message), format, args);
    va_end(args);

    if (sema->error_count == 1) {
        sema->error_module = error->module;
        sema->error_line = line;
        sema->error_column = column;
        memcpy(sema->error_message, error->message, sizeof(sema->error_message));
    }
}

static bool is_self_name(Token name) {
    return name.length == 4 && memcmp(name.start, "self", 4) == 0;
}

// how to fix the error set_error just made, nothing when that error was not kept
static void set_help(Sema *sema, const char *format, ...) {
    if (!sema->recorded)
        return;
    SemaError *error = &sema->errors[sema->error_count - 1];
    va_list args;
    va_start(args, format);
    vsnprintf(error->help, sizeof(error->help), format, args);
    va_end(args);
}

// edits that turn a into b, names longer than 63 bytes are never close to anything
static size_t distance(const char *a, size_t a_length, const char *b, size_t b_length) {
    if (a_length > 63 || b_length > 63)
        return 64;
    size_t row[64];
    for (size_t j = 0; j <= b_length; j++)
        row[j] = j;
    for (size_t i = 1; i <= a_length; i++) {
        size_t diagonal = row[0];
        row[0] = i;
        for (size_t j = 1; j <= b_length; j++) {
            size_t above = row[j];
            size_t best = diagonal + (a[i - 1] != b[j - 1]);
            if (above + 1 < best)
                best = above + 1;
            if (row[j - 1] + 1 < best)
                best = row[j - 1] + 1;
            row[j] = best;
            diagonal = above;
        }
    }
    return row[b_length];
}

// the closest of the candidates so far, it has to be within two edits and shorter than starting over
typedef struct {
    const char *best;
    size_t length;
    size_t distance;
} Suggestion;

static void consider(Suggestion *suggestion, Token name, const char *candidate, size_t length) {
    if (memchr(candidate, '.', length))
        return;
    size_t d = distance(name.start, name.length, candidate, length);
    if (d <= 2 && d < name.length && d < suggestion->distance) {
        suggestion->best = candidate;
        suggestion->length = length;
        suggestion->distance = d;
    }
}

static void suggest(Sema *sema, const Suggestion *suggestion) {
    if (suggestion->best)
        set_help(sema, "did you mean '%.*s'?", (int)suggestion->length, suggestion->best);
}

static bool is_numeric(Type type) {
    return type_is_integer(type) || type_is_float(type);
}

static bool same_name(Token a, Token b) {
    return a.length == b.length && memcmp(a.start, b.start, a.length) == 0;
}

static Symbol *scope_find(Scope *scope, Token name) {
    for (size_t i = 0; i < scope->count; i++) {
        if (scope->symbols[i].owner == TYPE_UNKNOWN && same_name(scope->symbols[i].name, name))
            return &scope->symbols[i];
    }

    return NULL;
}

// methods live in the outermost scope next to the builtins
static Symbol *find_method(Scope *scope, Type owner, Token name) {
    while (scope->parent)
        scope = scope->parent;

    for (size_t i = 0; i < scope->count; i++) {
        if (scope->symbols[i].owner == owner && same_name(scope->symbols[i].name, name))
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

// the visible name closest to one that is not there, methods and names the compiler made left out
static void suggest_name(Sema *sema, Scope *scope, Token name) {
    Suggestion suggestion = {.distance = 3};
    for (; scope; scope = scope->parent) {
        for (size_t i = 0; i < scope->count; i++) {
            const Symbol *symbol = &scope->symbols[i];
            if (symbol->owner == TYPE_UNKNOWN)
                consider(&suggestion, name, symbol->name.start, symbol->name.length);
        }
    }
    suggest(sema, &suggestion);
}

// a variable that cannot change, and what to do instead
static void immutable_help(Sema *sema, const Symbol *symbol) {
    Token name = symbol->name;
    if (symbol->is_param)
        set_help(sema, "it cannot change, copy it into a mut variable first");
    else if (is_self_name(name))
        set_help(sema, "the method has to take mut self to change it");
    else
        set_help(sema, "declare it as `mut %.*s = ...` to change it", (int)name.length, name.start);
}

static Symbol *scope_push(Sema *sema, Scope *scope, Symbol symbol) {
    if (scope->count == scope->capacity) {
        size_t new_cap = scope->capacity == 0 ? 8 : scope->capacity * 2;
        Symbol *grown = realloc(scope->symbols, new_cap * sizeof(Symbol));
        if (!grown) {
            set_error(sema, symbol.name.line, symbol.name.column, "out of memory");
            return NULL;
        }

        scope->symbols = grown;
        scope->capacity = new_cap;
    }

    scope->symbols[scope->count] = symbol;
    return &scope->symbols[scope->count++];
}

static Symbol *scope_add_symbol(Sema *sema, Scope *scope, Symbol symbol) {
    if (scope_find(scope, symbol.name)) {
        set_error(
            sema,
            symbol.name.line,
            symbol.name.column,
            "'%.*s' is already declared",
            (int)symbol.name.length,
            symbol.name.start
        );
        return NULL;
    }

    return scope_push(sema, scope, symbol);
}

static bool scope_add(Sema *sema, Scope *scope, Token name, bool is_mutable, Type type) {
    Symbol symbol = {.name = name, .is_mutable = is_mutable, .type = type};
    return scope_add_symbol(sema, scope, symbol) != NULL;
}

static void scope_free(Scope *scope) {
    for (size_t i = 0; i < scope->count; i++)
        free(scope->symbols[i].param_types);
    free(scope->symbols);
}

static Symbol *lookup_in(Sema *sema, Token module, Token name);

// module.Name, a type another file made pub
static bool module_type(Sema *sema, const AstType *type, Type *out) {
    Token name = type->name;
    Symbol *symbol = lookup_in(sema, type->module, name);
    if (!symbol)
        return false;
    if (!symbol->is_type || (symbol->generic != NULL) != (type->kind == AST_TYPE_GENERIC)) {
        set_error(sema, name.line, name.column, symbol->generic ? "'%.*s' needs type arguments, like %.*s[...]"
                                                                : "'%.*s' is not a type with arguments",
                  (int)name.length, name.start, (int)name.length, name.start);
        return false;
    }
    *out = symbol->type;
    return true;
}

static bool resolve_name(Sema *sema, Scope *scope, Token name, Type *out) {
    if (type_from_token(name.type, out))
        return true;

    Symbol *symbol = name.type == TOKEN_IDENTIFIER ? lookup(scope, name) : NULL;
    if (!symbol && name.type == TOKEN_IDENTIFIER && type_from_word(name, out))
        return true;
    if (symbol && symbol->is_type && symbol->generic) {
        set_error(sema, name.line, name.column, "'%.*s' needs type arguments, like %.*s[...]", (int)name.length,
                  name.start, (int)name.length, name.start);
        return false;
    }
    if (symbol && symbol->is_type) {
        *out = symbol->type;
        return true;
    }

    set_error(sema, name.line, name.column, "unknown type '%.*s'", (int)name.length, name.start);
    return false;
}

static bool array_type(Sema *sema, uint32_t line, uint32_t column, Type elem, uint64_t length, Type *out) {
    *out = type_array(elem, length);
    if (*out == TYPE_UNKNOWN) {
        set_error(sema, line, column, "out of memory");
        return false;
    }
    return true;
}

static bool slice_type(Sema *sema, uint32_t line, uint32_t column, Type elem, Type *out) {
    *out = type_slice(elem);
    if (*out == TYPE_UNKNOWN) {
        set_error(sema, line, column, "out of memory");
        return false;
    }
    return true;
}

static bool is_sequence(Type type) {
    TypeKind kind = type_kind(type);
    return kind == TYPE_KIND_ARRAY || kind == TYPE_KIND_SLICE;
}

// through a reference an owned value can only be lent, and the inside of a box is lent straight away
static Type lent_type(Type type) {
    if (!type_owned(type))
        return type;
    const TypeInfo *info = type_info(type);
    return type_ref(info && info->kind == TYPE_KIND_BOX ? info->elem : type, false);
}

static bool array_length(Sema *sema, Token token, uint64_t *out) {
    if (lexer_int_value(token, out))
        return true;

    set_error(sema, token.line, token.column, "array length out of range");
    return false;
}

static bool resolve_type(Sema *sema, Scope *scope, const AstType *type, Type *out);

static bool is_word(Token token, const char *text) {
    return token.length == strlen(text) && memcmp(token.start, text, token.length) == 0;
}

static bool instance_type(Sema *sema, const AstStmt *origin, const Type *args, size_t count, Type *out);

// a generic struct or enum from the program
static bool resolve_instance(Sema *sema, Scope *scope, const AstType *type, const AstStmt *origin, Type *out) {
    Token name = type->name;
    size_t wanted = origin->kind == AST_STMT_STRUCT_DECL ? origin->as.struct_decl.type_param_count
                                                         : origin->as.enum_decl.type_param_count;
    if (type->arg_count != wanted) {
        set_error(sema, name.line, name.column, "%.*s takes %zu types, got %zu", (int)name.length, name.start, wanted,
                  type->arg_count);
        return false;
    }

    Type *args = calloc(wanted + 1, sizeof(Type));
    bool ok = args != NULL;
    if (!ok)
        set_error(sema, name.line, name.column, "out of memory");
    for (size_t i = 0; ok && i < wanted; i++)
        ok = resolve_type(sema, scope, type->args[i], &args[i]);

    ok = ok && instance_type(sema, origin, args, wanted, out);
    free(args);
    return ok;
}

// Option, Result and Box are builtin, the rest come from the program
static bool resolve_generic(Sema *sema, Scope *scope, const AstType *type, Type *out) {
    Token name = type->name;
    Type ignored;
    if (type->has_module && !module_type(sema, type, &ignored))
        return false;
    Symbol *symbol = type->has_module ? lookup_in(sema, type->module, name) : lookup(scope, name);
    if (symbol && symbol->is_type && symbol->generic)
        return resolve_instance(sema, scope, type, symbol->generic, out);
    bool one = is_word(name, "Option") || is_word(name, "Box") || is_word(name, "Vec");
    size_t wanted = one ? 1 : is_word(name, "Result") || is_word(name, "Map") ? 2 : 0;
    if (wanted == 0) {
        set_error(sema, name.line, name.column, "unknown generic type '%.*s'", (int)name.length, name.start);
        return false;
    }

    if (type->arg_count != wanted) {
        set_error(sema, name.line, name.column, "%.*s takes %zu types, got %zu",
                  (int)name.length, name.start, wanted, type->arg_count);
        return false;
    }

    Type args[2];
    for (size_t i = 0; i < wanted; i++) {
        if (!resolve_type(sema, scope, type->args[i], &args[i]))
            return false;
    }

    // keys are hashed and compared by their bytes or their text
    bool plain_key = type_is_integer(args[0]) || args[0] == TYPE_CHAR || args[0] == TYPE_BOOL;
    if (is_word(name, "Map") && !plain_key && args[0] != TYPE_STR && args[0] != TYPE_STRING) {
        set_error(sema, name.line, name.column, "Map keys must be integers, char, bool, str or String, found %s",
                  type_name(args[0]));
        return false;
    }

    *out = is_word(name, "Box")   ? type_box(args[0])
           : is_word(name, "Vec") ? type_vec(args[0])
           : is_word(name, "Map") ? type_map(args[0], args[1])
           : wanted == 1          ? type_option(args[0])
                                  : type_result(args[0], args[1]);
    if (*out == TYPE_UNKNOWN) {
        set_error(sema, name.line, name.column, "out of memory");
        return false;
    }
    return true;
}

static bool resolve_type(Sema *sema, Scope *scope, const AstType *type, Type *out) {
    switch (type->kind) {
        case AST_TYPE_NAME:
            return type->has_module ? module_type(sema, type, out) : resolve_name(sema, scope, type->name, out);

        case AST_TYPE_ARRAY: {
            Type elem;
            uint64_t length;
            return resolve_type(sema, scope, type->elem, &elem) && array_length(sema, type->length, &length) &&
                   array_type(sema, type->name.line, type->name.column, elem, length, out);
        }

        case AST_TYPE_SLICE: {
            Type elem;
            if (!resolve_type(sema, scope, type->elem, &elem))
                return false;
            return slice_type(sema, type->name.line, type->name.column, elem, out);
        }

        case AST_TYPE_GENERIC:
            return resolve_generic(sema, scope, type, out);

        case AST_TYPE_REF:
        case AST_TYPE_PTR: {
            Type elem;
            if (!resolve_type(sema, scope, type->elem, &elem))
                return false;
            *out = type->kind == AST_TYPE_PTR ? type_ptr(elem) : type_ref(elem, type->is_mut);
            if (*out == TYPE_UNKNOWN) {
                set_error(sema, type->name.line, type->name.column, "out of memory");
                return false;
            }
            return true;
        }
    }

    return false;
}

// a generic declaration copied for one set of types
typedef struct {
    const AstStmt *origin;
    Type *args;
    size_t arg_count;
    // functions and methods: the copy that is checked and lowered like any other function
    AstStmt *decl;
    Symbol symbol;
    bool checked;
    // structs and enums
    Type type;
    // the type parameters as type names for args, its parent is the globals
    Scope scope;
} Instance;

// impl Name[T] { ... }, its methods are copied when a Name[...] calls one
typedef struct {
    AstStmt *impl;
    const AstStmt *origin;
} GenericImpl;

typedef struct SemaGenerics SemaGenerics;

// a String lent to a str parameter, or a str parameter handed on to another one (then by is set)
typedef struct {
    const AstParam *param;
    bool *by;
    uint32_t line;
    uint32_t column;
    uint32_t module;
} Lend;

struct SemaGenerics {
    AstProgram *program;
    // one scope of globals per file, a generic is copied into the scope of the file it is written in
    Scope *scopes;
    size_t scope_count;
    Instance **instances;
    size_t count;
    size_t capacity;
    GenericImpl *impls;
    size_t impl_count;
    size_t impl_capacity;
    // ids go on from the plain functions, copies are lowered after them
    uint32_t next_id;
    size_t type_count;
    Lend *lends;
    size_t lend_count;
    size_t lend_capacity;
};

// import a.b in the file being checked makes b mean that module
static bool find_import(const Sema *sema, Token name, uint32_t *out) {
    const AstProgram *program = sema->generics->program;
    for (size_t i = 0; i < program->count; i++) {
        const AstStmt *stmt = program->stmts[i];
        if (stmt->kind == AST_STMT_IMPORT && stmt->module == sema->module &&
            same_name(stmt->as.import.path[stmt->as.import.count - 1], name)) {
            *out = stmt->as.import.module;
            return true;
        }
    }
    return false;
}

// module.name from outside the module only sees what it made pub
static Symbol *lookup_in(Sema *sema, Token module, Token name) {
    uint32_t target;
    if (!find_import(sema, module, &target)) {
        set_error(sema, module.line, module.column, "unknown module '%.*s', import it first", (int)module.length,
                  module.start);
        return NULL;
    }

    Symbol *symbol = scope_find(&sema->generics->scopes[target], name);
    if (!symbol || !symbol->is_pub) {
        set_error(sema, name.line, name.column, symbol ? "'%.*s' is not pub in %.*s" : "no '%.*s' in %.*s",
                  (int)name.length, name.start, (int)module.length, module.start);
        return NULL;
    }
    return symbol;
}

// the len a for loop makes for itself, lookup_ident knows this text by its address
static const char builtin_len[] = "len";

static Symbol *lookup_ident(Sema *sema, Scope *scope, const AstExpr *ident) {
    // the len a for loop made for itself, a variable named len cannot hide it
    if (ident->as.ident.name.start == builtin_len) {
        while (scope->parent)
            scope = scope->parent;
        return scope_find(scope, ident->as.ident.name);
    }
    if (ident->as.ident.has_module)
        return lookup_in(sema, ident->as.ident.module, ident->as.ident.name);
    return lookup(scope, ident->as.ident.name);
}

// module.name becomes an ident that remembers the module, then everything else treats it like a plain name.
// shortcut: an import hides a variable of the same name in module.x, rename one of them if both are needed
static void qualify(Sema *sema, AstExpr *expr) {
    if (expr->kind != AST_EXPR_FIELD)
        return;
    AstExpr *base = expr->as.field.base;
    uint32_t target;
    if (base->kind != AST_EXPR_IDENT || base->as.ident.has_module || !find_import(sema, base->as.ident.name, &target))
        return;

    Token module = base->as.ident.name;
    Token name = expr->as.field.name;
    ast_expr_free(base);
    memset(&expr->as, 0, sizeof(expr->as));
    expr->kind = AST_EXPR_IDENT;
    expr->line = name.line;
    expr->column = name.column;
    expr->as.ident.name = name;
    expr->as.ident.has_module = true;
    expr->as.ident.module = module;
    expr->as.ident.module_index = target;
}

// types from an imported file are named module.Name, so two files can each have their own Point
static Token type_label(const Sema *sema, const AstStmt *stmt, Token name, char *buffer, size_t size) {
    if (stmt->module == 0)
        return name;
    Token module = sema->generics->program->modules[stmt->module].name;
    int length = snprintf(buffer, size, "%.*s.%.*s", (int)module.length, module.start, (int)name.length, name.start);
    name.start = buffer;
    name.length = length < 0 ? 0 : (size_t)length < size ? (size_t)length : size - 1;
    return name;
}

// shortcut: a generic that calls itself with ever bigger types would never stop, so copies are capped
static const size_t max_instances = 4096;

static const Token *type_params_of(const AstStmt *stmt, size_t *count) {
    switch (stmt->kind) {
        case AST_STMT_FUNC_DECL:
            *count = stmt->as.func_decl.type_param_count;
            return stmt->as.func_decl.type_params;
        case AST_STMT_STRUCT_DECL:
            *count = stmt->as.struct_decl.type_param_count;
            return stmt->as.struct_decl.type_params;
        case AST_STMT_ENUM_DECL:
            *count = stmt->as.enum_decl.type_param_count;
            return stmt->as.enum_decl.type_params;
        default:
            *count = 0;
            return NULL;
    }
}

static bool bind_type_params(Sema *sema, Scope *scope, const Token *params, size_t count, const Type *args) {
    for (size_t i = 0; i < count; i++) {
        Symbol symbol = {.name = params[i], .is_type = true, .type = args[i]};
        if (!scope_add_symbol(sema, scope, symbol))
            return false;
    }
    return true;
}

static Instance *find_instance(const SemaGenerics *generics, const AstStmt *origin, const Type *args, size_t count) {
    for (size_t i = 0; i < generics->count; i++) {
        Instance *instance = generics->instances[i];
        if (instance->origin == origin && instance->arg_count == count &&
            (count == 0 || memcmp(instance->args, args, count * sizeof(Type)) == 0))
            return instance;
    }
    return NULL;
}

static Instance *add_instance(Sema *sema, const AstStmt *origin, const Type *args, size_t count, Token at) {
    SemaGenerics *generics = sema->generics;
    if (generics->count >= max_instances) {
        set_error(sema, at.line, at.column, "too many generic copies, does a generic use itself with ever bigger types?");
        return NULL;
    }

    if (generics->count == generics->capacity) {
        size_t new_cap = generics->capacity == 0 ? 16 : generics->capacity * 2;
        Instance **grown = realloc(generics->instances, new_cap * sizeof(Instance *));
        if (!grown) {
            set_error(sema, at.line, at.column, "out of memory");
            return NULL;
        }
        generics->instances = grown;
        generics->capacity = new_cap;
    }

    Instance *instance = calloc(1, sizeof(Instance));
    Type *copy = malloc((count + 1) * sizeof(Type));
    if (!instance || !copy) {
        free(instance);
        free(copy);
        set_error(sema, at.line, at.column, "out of memory");
        return NULL;
    }

    memcpy(copy, args, count * sizeof(Type));
    *instance = (Instance){.origin = origin, .args = copy, .arg_count = count, .scope = {.parent = &generics->scopes[origin->module]}};
    generics->instances[generics->count++] = instance;
    return instance;
}

static Token type_decl_name(const AstStmt *stmt);
static bool declare_struct_fields(Sema *sema, Scope *globals, const AstStmt *stmt, Type type);
static bool declare_enum_variants(Sema *sema, Scope *globals, const AstStmt *stmt, Type type);
static bool declare_signature(Sema *sema, Scope *globals, AstStmt *stmt, Symbol *out);
static bool holds_itself(Type type, size_t depth);

// Name[args] for a generic struct or enum, made the first time and found again after that.
// it is remembered before its fields are worked out, so a field can point back at it through a box
static bool instance_type(Sema *sema, const AstStmt *origin, const Type *args, size_t count, Type *out) {
    SemaGenerics *generics = sema->generics;
    Instance *instance = find_instance(generics, origin, args, count);
    if (instance) {
        *out = instance->type;
        return true;
    }

    Token name = type_decl_name(origin);
    if (!(instance = add_instance(sema, origin, args, count, name)))
        return false;

    bool is_struct = origin->kind == AST_STMT_STRUCT_DECL;
    char label[256];
    instance->checked = true;
    instance->type = type_instance(is_struct ? TYPE_KIND_STRUCT : TYPE_KIND_ENUM,
                                   type_label(sema, origin, name, label, sizeof(label)), origin, args, count);
    if (instance->type == TYPE_UNKNOWN) {
        set_error(sema, name.line, name.column, "out of memory");
        return false;
    }

    // the fields are written in the generic's own file
    size_t param_count;
    const Token *params = type_params_of(origin, &param_count);
    uint32_t caller = sema->module;
    sema->module = origin->module;
    bool ok = bind_type_params(sema, &instance->scope, params, param_count, args) &&
              (is_struct ? declare_struct_fields(sema, &instance->scope, origin, instance->type)
                         : declare_enum_variants(sema, &instance->scope, origin, instance->type));
    if (ok)
        sema->module = caller;

    if (ok && holds_itself(instance->type, generics->type_count + generics->count)) {
        set_error(sema, name.line, name.column, "%s contains itself", type_name(instance->type));
        ok = false;
    }

    *out = instance->type;
    return ok;
}

// a copy of a generic function, or of a method from a generic impl where owner is the type it belongs to.
// params are the names bound to args, the function's own or the impl's
static Instance *instance_func(Sema *sema, AstStmt *origin, const Type *args, size_t count, Type owner,
                               const Token *params) {
    SemaGenerics *generics = sema->generics;
    Instance *instance = find_instance(generics, origin, args, count);
    if (instance)
        return instance;

    Token name = origin->as.func_decl.name;
    if (!(instance = add_instance(sema, origin, args, count, name)))
        return NULL;

    AstStmt *decl = ast_stmt_clone(origin);
    AstStmt **grown = decl ? realloc(generics->program->stmts, (generics->program->count + 1) * sizeof(AstStmt *)) : NULL;
    if (!grown) {
        ast_stmt_free(decl);
        set_error(sema, name.line, name.column, "out of memory");
        return NULL;
    }

    // the copy is a plain function now, so lowering treats it like one
    free(decl->as.func_decl.type_params);
    decl->as.func_decl.type_params = NULL;
    decl->as.func_decl.type_param_count = 0;
    decl->as.func_decl.owner = owner;
    decl->as.func_decl.id = generics->next_id++;
    generics->program->stmts = grown;
    generics->program->stmts[generics->program->count++] = decl;
    instance->decl = decl;

    uint32_t caller = sema->module;
    sema->module = origin->module;
    if (!bind_type_params(sema, &instance->scope, params, count, args) ||
        !declare_signature(sema, &instance->scope, decl, &instance->symbol))
        return NULL;
    sema->module = caller;
    return instance;
}

static bool is_type_param(Token name, const Token *params, size_t count, size_t *out) {
    for (size_t i = 0; name.type == TOKEN_IDENTIFIER && i < count; i++) {
        if (same_name(params[i], name)) {
            *out = i;
            return true;
        }
    }
    return false;
}

// lines a written type up with a real one and fills in the type parameters it meets.
// shapes that do not fit are left alone, comparing the types afterwards reports them better
// at is the value the real type came from, clashes are reported there
static bool unify(Sema *sema, const AstType *pattern, Type actual, const Token *params, size_t count, Type *args,
                  const AstExpr *at) {
    const TypeInfo *info = type_info(actual);
    size_t index;
    if (actual == TYPE_UNKNOWN)
        return true;

    switch (pattern->kind) {
        case AST_TYPE_NAME:
            if (!is_type_param(pattern->name, params, count, &index))
                return true;
            if (args[index] == TYPE_UNKNOWN)
                args[index] = actual;
            if (args[index] == actual)
                return true;
            set_error(sema, at->line, at->column, "type parameter '%.*s' is both %s and %s",
                      (int)pattern->name.length, pattern->name.start, type_name(args[index]), type_name(actual));
            return false;

        case AST_TYPE_ARRAY:
        case AST_TYPE_SLICE:
        case AST_TYPE_REF:
        case AST_TYPE_PTR: {
            TypeKind wanted = pattern->kind == AST_TYPE_ARRAY ? TYPE_KIND_ARRAY
                              : pattern->kind == AST_TYPE_SLICE ? TYPE_KIND_SLICE
                              : pattern->kind == AST_TYPE_PTR   ? TYPE_KIND_PTR
                                                                : TYPE_KIND_REF;
            return !info || info->kind != wanted || unify(sema, pattern->elem, info->elem, params, count, args, at);
        }

        case AST_TYPE_GENERIC: {
            if (!info)
                return true;
            Token name = pattern->name;
            Type inner[2] = {info->elem, info->error};
            const Type *found = inner;
            size_t found_count = 0;
            if (is_word(name, "Option") && info->generic == TYPE_GENERIC_OPTION)
                found_count = 1;
            else if (is_word(name, "Result") && info->generic == TYPE_GENERIC_RESULT)
                found_count = 2;
            else if ((is_word(name, "Box") && info->kind == TYPE_KIND_BOX) || (is_word(name, "Vec") && info->kind == TYPE_KIND_VEC))
                found_count = 1;
            else if (is_word(name, "Map") && info->kind == TYPE_KIND_MAP) {
                inner[0] = info->key;
                inner[1] = info->elem;
                found_count = 2;
            }
            else if (info->origin && same_name(type_decl_name(info->origin), name)) {
                found = info->args;
                found_count = info->arg_count;
            }

            for (size_t i = 0; i < found_count && i < pattern->arg_count; i++) {
                if (!unify(sema, pattern->args[i], found[i], params, count, args, at))
                    return false;
            }
            return true;
        }
    }
    return true;
}

static bool mentions_unbound(const AstType *pattern, const Token *params, size_t count, const Type *args) {
    size_t index;
    if (pattern->kind == AST_TYPE_NAME)
        return is_type_param(pattern->name, params, count, &index) && args[index] == TYPE_UNKNOWN;
    if (pattern->elem && mentions_unbound(pattern->elem, params, count, args))
        return true;
    for (size_t i = 0; i < pattern->arg_count; i++) {
        if (mentions_unbound(pattern->args[i], params, count, args))
            return true;
    }
    return false;
}

// what a written type means with the parameters known so far, unknown while some are missing.
// it tells literals what to become, like the 1 in push(v, 1) for a Vec[uint]
static bool pattern_hint(Sema *sema, const AstStmt *origin, const AstType *pattern, const Token *params, size_t count,
                         const Type *args, Type *out) {
    *out = TYPE_UNKNOWN;
    if (mentions_unbound(pattern, params, count, args))
        return true;

    uint32_t caller = sema->module;
    sema->module = origin->module;
    Scope bound = {.parent = &sema->generics->scopes[origin->module]};
    bool ok = bind_type_params(sema, &bound, params, count, args) && resolve_type(sema, &bound, pattern, out);
    scope_free(&bound);
    if (ok)
        sema->module = caller;
    return ok;
}

// every parameter has to be found, there is no way to write them out at the call yet
static bool all_inferred(Sema *sema, const AstExpr *at, const Token *params, size_t count, const Type *args) {
    for (size_t i = 0; i < count; i++) {
        if (args[i] == TYPE_UNKNOWN) {
            set_error(sema, at->line, at->column, "cannot infer type parameter '%.*s'", (int)params[i].length,
                      params[i].start);
            return false;
        }
    }
    return true;
}

// a generic name like Pair or Tree on its own takes its types from where the value goes
static bool expected_instance(Sema *sema, const Symbol *symbol, Type expected, uint32_t line, uint32_t column,
                              Type *out) {
    const TypeInfo *info = type_info(expected);
    if (info && info->origin == symbol->generic) {
        *out = expected;
        return true;
    }

    Token name = symbol->name;
    set_error(sema, line, column, "cannot infer the types of %.*s here, write the type out", (int)name.length,
              name.start);
    return false;
}

// a plain type, or any copy of a generic one
static bool symbol_names(const Symbol *symbol, Type type) {
    const TypeInfo *info = type_info(type);
    return symbol->generic ? info && info->origin == symbol->generic : symbol->type == type;
}

static bool check_expr(Sema *sema, Scope *scope, AstExpr *expr, Type expected);

// checks values against written types and works out the type parameters from them
static bool infer_from_values(Sema *sema, Scope *scope, AstExpr *const *values, const AstType *const *patterns,
                              size_t value_count, const AstStmt *origin, const AstExpr *at, Type *out) {
    size_t count;
    const Token *params = type_params_of(origin, &count);
    Type *args = calloc(count, sizeof(Type));
    bool ok = args != NULL;
    if (!ok)
        set_error(sema, at->line, at->column, "out of memory");

    for (size_t i = 0; ok && i < value_count; i++) {
        Type hint;
        ok = pattern_hint(sema, origin, patterns[i], params, count, args, &hint) && check_expr(sema, scope, values[i], hint) &&
             unify(sema, patterns[i], values[i]->type, params, count, args, values[i]);
    }

    ok = ok && all_inferred(sema, at, params, count, args) && instance_type(sema, origin, args, count, out);
    free(args);
    return ok;
}

static bool is_int_literal(const AstExpr *expr) {
    if (expr->kind == AST_EXPR_UNARY && expr->as.unary.op == TOKEN_MINUS)
        return is_int_literal(expr->as.unary.operand);
    return expr->kind == AST_EXPR_INT;
}

// a negated literal may go one past INT64_MAX so -9223372036854775808 fits
static bool check_int_literal(Sema *sema, AstExpr *expr, Type expected, bool negated) {
    Type type = type_is_integer(expected) ? expected : TYPE_INT;
    unsigned bits = type_bits(type) - type_is_signed(type);
    uint64_t max = (bits == 64 ? UINT64_MAX : ((uint64_t)1 << bits) - 1) + (negated && type_is_signed(type) ? 1 : 0);
    uint64_t value;

    if (!lexer_int_value(expr->as.literal.token, &value) || value > max) {
        set_error(sema, expr->line, expr->column, "integer literal out of range for %s", type_name(type));
        return false;
    }

    expr->type = type;
    return true;
}

static bool check_expr(Sema *sema, Scope *scope, AstExpr *expr, Type expected);
static bool check_value(Sema *sema, Scope *scope, AstExpr *value, Type expected);
static bool check_field(Sema *sema, Scope *scope, AstExpr *expr, bool base_checked, Type expected);
// what a place is needed for, it only changes the messages
typedef enum {
    PLACE_ASSIGN,
    PLACE_METHOD,
    PLACE_BORROW
} PlaceUse;

static bool check_place(Sema *sema, Scope *scope, AstExpr *target, PlaceUse use);
static bool check_inner_place(Sema *sema, Scope *scope, AstExpr *base, PlaceUse use);
static bool check_ref(Sema *sema, Scope *scope, AstExpr *expr);
static bool not_in_packed(Sema *sema, const AstExpr *place, const char *what);
static bool not_kept_ref(Sema *sema, const AstExpr *value);
static bool auto_deref(Sema *sema, AstExpr **base);
static bool take(Sema *sema, Scope *scope, AstExpr *value);

// reading a part of a fresh owned value would leave the rest with nobody to free it
static bool not_owned_temp(Sema *sema, const AstExpr *base) {
    bool fresh = base->kind == AST_EXPR_CALL || base->kind == AST_EXPR_STRUCT || base->kind == AST_EXPR_ARRAY ||
                 (base->kind == AST_EXPR_UNARY && base->as.unary.op == TOKEN_QUESTION);
    if (!fresh || !type_owned(base->type))
        return true;

    set_error(sema, base->line, base->column, "store this %s in a variable first, it owns memory", type_name(base->type));
    set_help(sema, "give it a name first, like `value = ...;`, and use the name");
    return false;
}

// extern calls and raw memory are only for code that says it knows what it is doing
static bool unchecked(Sema *sema, const AstExpr *at, const char *what) {
    if (sema->ikwid_depth > 0)
        return true;
    set_error(sema, at->line, at->column, "%s needs ikwid { } or an ikwid func", what);
    set_help(sema, "nili cannot check this, wrap it in ikwid { } once you know it is safe");
    return false;
}

// x? is the value inside a Some or Ok, a None or an Err is returned as it is
static bool check_try(Sema *sema, Scope *scope, AstExpr *expr) {
    AstExpr *operand = expr->as.unary.operand;
    if (!check_expr(sema, scope, operand, TYPE_UNKNOWN))
        return false;

    const TypeInfo *info = type_info(operand->type);
    TypeGeneric kind = info ? info->generic : TYPE_GENERIC_NONE;
    if (kind != TYPE_GENERIC_OPTION && kind != TYPE_GENERIC_RESULT) {
        set_error(sema, expr->line, expr->column, "? needs an Option or a Result, found %s", type_name(operand->type));
        return false;
    }
    if (sema->defer_depth > 0) {
        set_error(sema, expr->line, expr->column, "cannot use ? inside a defer");
        return false;
    }

    const TypeInfo *ret = type_info(sema->return_type);
    bool fits = ret && ret->generic == kind && (kind == TYPE_GENERIC_OPTION || ret->error == info->error);
    if (!fits) {
        set_error(sema, expr->line, expr->column, kind == TYPE_GENERIC_OPTION ? "? on an Option needs the function to return an Option"
                  : "? on a Result needs the function to return a Result with error %s", type_name(info->error));
        return false;
    }

    expr->type = info->elem;
    return take(sema, scope, operand);
}

static bool check_unary(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    AstExpr *operand = expr->as.unary.operand;

    if (expr->as.unary.op == TOKEN_QUESTION)
        return check_try(sema, scope, expr);

    // ! flips a bool, or every bit of an integer
    if (expr->as.unary.op == TOKEN_BANG) {
        if (!check_expr(sema, scope, operand, type_is_integer(expected) ? expected : TYPE_BOOL))
            return false;
        if (operand->type != TYPE_BOOL && !type_is_integer(operand->type) && operand->type != TYPE_UNKNOWN) {
            set_error(sema, operand->line, operand->column, "! needs a bool or an integer, found %s",
                      type_name(operand->type));
            return false;
        }
        expr->type = operand->type;
        return take(sema, scope, operand);
    }

    bool ok = operand->kind == AST_EXPR_INT && (!type_is_integer(expected) || type_is_signed(expected))
        ? check_int_literal(sema, operand, expected, true)
        : check_expr(sema, scope, operand, expected);
    if (!ok)
        return false;

    if (!type_is_signed(operand->type) && !type_is_float(operand->type) && operand->type != TYPE_UNKNOWN) {
        set_error(sema, expr->line, expr->column, "cannot negate %s", type_name(operand->type));
        return false;
    }

    expr->type = operand->type;
    return true;
}

static bool is_bit_op(TokenType op) {
    return op == TOKEN_AMP || op == TOKEN_PIPE || op == TOKEN_CARET || op == TOKEN_LESS_LESS ||
           op == TOKEN_GREATER_GREATER || op == TOKEN_AMP_EQUAL || op == TOKEN_PIPE_EQUAL ||
           op == TOKEN_CARET_EQUAL || op == TOKEN_LESS_LESS_EQUAL || op == TOKEN_GREATER_GREATER_EQUAL;
}

static bool check_binary(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    TokenType op = expr->as.binary.op;

    if (op == TOKEN_AND_AND || op == TOKEN_PIPE_PIPE) {
        if (!check_value(sema, scope, expr->as.binary.left, TYPE_BOOL) ||
            !check_value(sema, scope, expr->as.binary.right, TYPE_BOOL))
            return false;
        expr->type = TYPE_BOOL;
        return true;
    }

    bool is_bits = is_bit_op(op);
    bool is_arithmetic = is_bits || op == TOKEN_PLUS || op == TOKEN_MINUS || op == TOKEN_STAR ||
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

    // String and str compare by their bytes either way round
    bool is_text = (left == TYPE_STR || left == TYPE_STRING) && (right == TYPE_STR || right == TYPE_STRING);
    if (left != right && !is_text) {
        set_error(sema, expr->line, expr->column, "mismatched types %s and %s", type_name(left), type_name(right));
        return false;
    }

    if (is_text && (!not_owned_temp(sema, expr->as.binary.left) || !not_owned_temp(sema, expr->as.binary.right)))
        return false;

    bool is_equality = op == TOKEN_EQUAL_EQUAL || op == TOKEN_BANG_EQUAL;
    bool allowed = is_bits ? type_is_integer(left)
                 : is_arithmetic ? is_numeric(left)
                 // shortcut: arrays cannot be compared with == yet, loop over them instead
                 : is_equality ? (left != TYPE_VOID && left != TYPE_FUNC &&
                                  (type_kind(left) == TYPE_KIND_BASIC || type_kind(left) == TYPE_KIND_PTR ||
                                   (type_kind(left) == TYPE_KIND_ENUM && type_info(left)->field_count == 0)))
                 : is_numeric(left) || left == TYPE_CHAR || is_text;

    if (!allowed) {
        set_error(sema, expr->line, expr->column, "operator not supported for %s", type_name(left));
        return false;
    }

    expr->type = is_arithmetic ? left : TYPE_BOOL;
    return true;
}

static bool find_variant(const TypeInfo *info, Token name, uint32_t *out) {
    for (size_t i = 0; i < info->variant_count; i++) {
        if (same_name(info->variant_names[i], name)) {
            *out = (uint32_t)i;
            return true;
        }
    }
    return false;
}

// Enum.Variant when base names an enum, null otherwise
static Symbol *enum_symbol(Sema *sema, Scope *scope, const AstExpr *base) {
    Symbol *symbol = base->kind == AST_EXPR_IDENT ? lookup_ident(sema, scope, base) : NULL;
    if (!symbol || !symbol->is_type)
        return NULL;
    if (symbol->generic)
        return symbol->generic->kind == AST_STMT_ENUM_DECL ? symbol : NULL;
    return type_kind(symbol->type) == TYPE_KIND_ENUM ? symbol : NULL;
}

static const AstVariant *template_variant(const AstStmt *origin, Token name) {
    for (size_t i = 0; i < origin->as.enum_decl.count; i++) {
        if (same_name(origin->as.enum_decl.variants[i].name, name))
            return &origin->as.enum_decl.variants[i];
    }
    return NULL;
}

static bool check_variant_name(Sema *sema, Type type, Token name, uint32_t *out) {
    if (find_variant(type_info(type), name, out))
        return true;

    set_error(sema, name.line, name.column, "no variant '%.*s' in %s", (int)name.length, name.start, type_name(type));
    return false;
}

// Shape.Circle(1.0) builds a variant, the values are checked like call arguments
static bool expect_checked(Sema *sema, Scope *scope, AstExpr *value, Type expected);

// prechecked values were already checked while the type parameters were worked out
static bool check_variant_call(Sema *sema, Scope *scope, AstExpr *expr, Type type, bool prechecked) {
    Token name = expr->as.call.callee->as.field.name;
    uint32_t variant;
    if (!check_variant_name(sema, type, name, &variant))
        return false;

    const TypeInfo *info = type_info(type);
    uint32_t size = info->variant_sizes[variant];
    if (expr->as.call.arg_count != size || size == 0) {
        set_error(sema, expr->line, expr->column, "variant '%.*s' takes %u values, got %zu",
                  (int)name.length, name.start, size, expr->as.call.arg_count);
        return false;
    }

    for (size_t i = 0; i < size; i++) {
        Type field = info->field_types[info->variant_starts[variant] + i];
        AstExpr *arg = expr->as.call.args[i];
        if (prechecked ? !expect_checked(sema, scope, arg, field) : !check_value(sema, scope, arg, field))
            return false;
    }

    expr->as.call.is_variant = true;
    expr->as.call.variant = variant;
    expr->type = type;
    return true;
}

static bool is_generic(Type type, TypeGeneric generic) {
    const TypeInfo *info = type_info(type);
    return info && info->generic == generic;
}

// Some(x) knows its type from x, Ok and Err need the Result type from where the value goes
static bool check_builtin_variant(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    Token name = expr->as.call.callee->as.ident.name;
    bool is_some = is_word(name, "Some");
    TypeGeneric generic = is_some ? TYPE_GENERIC_OPTION : TYPE_GENERIC_RESULT;

    if (expr->as.call.arg_count != 1) {
        set_error(sema, expr->line, expr->column, "%.*s takes 1 value, got %zu", (int)name.length, name.start,
                  expr->as.call.arg_count);
        return false;
    }

    AstExpr *arg = expr->as.call.args[0];
    if (!is_generic(expected, generic)) {
        if (!is_some) {
            set_error(sema, name.line, name.column, "cannot infer the type of %.*s(...), write the Result type out",
                      (int)name.length, name.start);
            return false;
        }

        if (!check_expr(sema, scope, arg, TYPE_UNKNOWN))
            return false;
        if (arg->type == TYPE_VOID) {
            set_error(sema, arg->line, arg->column, "cannot put a void value in Some");
            return false;
        }

        expected = type_option(arg->type);
        if (expected == TYPE_UNKNOWN) {
            set_error(sema, expr->line, expr->column, "out of memory");
            return false;
        }
    }

    const TypeInfo *info = type_info(expected);
    bool is_err = is_word(name, "Err");
    if (!check_value(sema, scope, arg, is_err ? info->error : info->elem))
        return false;

    // None and Ok come first in their enums
    expr->as.call.is_variant = true;
    expr->as.call.variant = is_some || is_err;
    expr->type = expected;
    return true;
}

// value.method() or Struct.method(), the method's symbol goes to out
// is_some and friends borrow the value, unwrap and unwrap_or take it
static bool check_helper(Sema *sema, Scope *scope, AstExpr *call, const TypeInfo *info) {
    AstExpr *callee = call->as.call.callee;
    AstExpr *base = callee->as.field.base;
    Token name = callee->as.field.name;
    bool is_option = info->generic == TYPE_GENERIC_OPTION;
    // the variant that means it worked: Some is 1, Ok is 0
    uint32_t good = is_option ? 1 : 0;

    // only: 0 for both, 1 for Option, 2 for Result
    struct {
        const char *name;
        int only;
        AstHelper helper;
        uint32_t variant;
        size_t args;
    } const helpers[] = {
        {"is_some", 1, AST_HELPER_IS, 1, 0},      {"is_none", 1, AST_HELPER_IS, 0, 0},
        {"is_ok", 2, AST_HELPER_IS, 0, 0},        {"is_err", 2, AST_HELPER_IS, 1, 0},
        {"unwrap", 0, AST_HELPER_UNWRAP, good, 0}, {"unwrap_or", 0, AST_HELPER_UNWRAP_OR, good, 1},
    };

    for (size_t i = 0; i < sizeof(helpers) / sizeof(helpers[0]); i++) {
        int only = helpers[i].only;
        if (!is_word(name, helpers[i].name) || (only == 1 && !is_option) || (only == 2 && is_option))
            continue;

        if (call->as.call.arg_count != helpers[i].args) {
            set_error(sema, call->line, call->column, "expected %zu arguments, got %zu", helpers[i].args,
                      call->as.call.arg_count);
            return false;
        }

        call->as.call.helper = helpers[i].helper;
        call->as.call.variant = helpers[i].variant;
        callee->type = TYPE_FUNC;
        if (helpers[i].helper == AST_HELPER_IS) {
            call->type = TYPE_BOOL;
            return not_owned_temp(sema, base);
        }

        call->type = info->elem;
        return take(sema, scope, base) &&
               (helpers[i].args == 0 || check_value(sema, scope, call->as.call.args[0], info->elem));
    }

    set_error(sema, name.line, name.column, "no method '%.*s' in %s", (int)name.length, name.start, type_name(base->type));
    return false;
}

static AstStmt *generic_impl_method(const SemaGenerics *generics, const AstStmt *origin, Token name,
                                    const GenericImpl **impl_out);
static bool check_position(Sema *sema, Scope *scope, AstExpr *index);
static bool check_place(Sema *sema, Scope *scope, AstExpr *target, PlaceUse use);
static bool check_borrows(Sema *sema, Scope *scope, AstExpr *expr, bool receiver_mut);

// items go in by value and are owned by the vec, so references cannot go in at all
static bool check_vec_item(Sema *sema, Scope *scope, AstExpr *value, Type elem) {
    return check_value(sema, scope, value, elem) && not_kept_ref(sema, value);
}

// == works for the basic types, and a Vec[String] is searched with a str or a String
static bool check_vec_contains(Sema *sema, Scope *scope, AstExpr *arg, Type elem) {
    bool comparable = elem == TYPE_STRING || (type_kind(elem) == TYPE_KIND_BASIC && elem != TYPE_VOID && elem != TYPE_FUNC);
    if (!comparable) {
        set_error(sema, arg->line, arg->column, "cannot search a Vec[%s], its items cannot be compared", type_name(elem));
        return false;
    }
    if (elem != TYPE_STRING)
        return check_value(sema, scope, arg, elem);

    if (!check_expr(sema, scope, arg, TYPE_UNKNOWN) || !not_owned_temp(sema, arg))
        return false;
    if (arg->type != TYPE_STR && arg->type != TYPE_STRING) {
        set_error(sema, arg->line, arg->column, "expected str or String, found %s", type_name(arg->type));
        return false;
    }
    return true;
}

// the methods of Vec, those that change it need a mutable place like a mut self method
static bool check_vec_method(Sema *sema, Scope *scope, AstExpr *call, Type vec) {
    AstExpr *callee = call->as.call.callee;
    AstExpr *base = callee->as.field.base;
    Token name = callee->as.field.name;
    Type elem = type_info(vec)->elem;
    AstExpr **args = call->as.call.args;

    struct {
        const char *name;
        size_t args;
        bool changes;
    } const methods[] = {
        {"push", 1, true},  {"pop", 0, true},       {"insert", 2, true}, {"remove", 1, true},
        {"clear", 0, true}, {"contains", 1, false}, {"clone", 0, false}, {"as_ptr", 0, false},
    };

    size_t found = sizeof(methods) / sizeof(methods[0]);
    for (size_t i = 0; i < sizeof(methods) / sizeof(methods[0]); i++) {
        if (is_word(name, methods[i].name))
            found = i;
    }
    if (found == sizeof(methods) / sizeof(methods[0])) {
        set_error(sema, name.line, name.column, "no method '%.*s' in %s", (int)name.length, name.start, type_name(vec));
        return false;
    }
    if (call->as.call.arg_count != methods[found].args) {
        set_error(sema, call->line, call->column, "expected %zu arguments, got %zu", methods[found].args,
                  call->as.call.arg_count);
        return false;
    }

    bool changes = methods[found].changes;
    if (changes ? !check_place(sema, scope, base, PLACE_METHOD) : !not_owned_temp(sema, base))
        return false;

    bool ok = true;
    call->type = TYPE_VOID;
    if (is_word(name, "push")) {
        ok = check_vec_item(sema, scope, args[0], elem);
    } else if (is_word(name, "pop")) {
        call->type = type_option(elem);
    } else if (is_word(name, "insert")) {
        ok = check_position(sema, scope, args[0]) && check_vec_item(sema, scope, args[1], elem);
    } else if (is_word(name, "remove")) {
        ok = check_position(sema, scope, args[0]);
        call->type = elem;
    } else if (is_word(name, "contains")) {
        ok = check_vec_contains(sema, scope, args[0], elem);
        call->type = TYPE_BOOL;
    } else if (is_word(name, "clone")) {
        // shortcut: items that own memory would need a deep copy, add one when it is needed
        if (type_owned(elem)) {
            set_error(sema, name.line, name.column, "cannot clone %s yet, its items own memory", type_name(vec));
            return false;
        }
        call->type = vec;
    } else if (is_word(name, "as_ptr")) {
        // for c: the items in place, null for an empty Vec, only good until the Vec changes
        if (!unchecked(sema, callee, "as_ptr"))
            return false;
        call->type = type_ptr(elem);
    }

    if (call->type == TYPE_UNKNOWN) {
        set_error(sema, call->line, call->column, "out of memory");
        return false;
    }

    callee->type = TYPE_FUNC;
    call->as.call.helper = AST_HELPER_VEC;
    return ok && check_borrows(sema, scope, call, changes);
}

// raw memory: read and write go through the pointer as they are written, for devices that watch them,
// offset only counts in items and is safe
static bool check_ptr_method(Sema *sema, Scope *scope, AstExpr *call, Type ptr) {
    AstExpr *callee = call->as.call.callee;
    Token name = callee->as.field.name;
    Type elem = type_info(ptr)->elem;
    bool is_read = is_word(name, "read");
    bool is_write = is_word(name, "write");

    if (!is_read && !is_write && !is_word(name, "offset")) {
        set_error(sema, name.line, name.column, "no method '%.*s' in %s", (int)name.length, name.start, type_name(ptr));
        return false;
    }
    size_t wanted = is_read ? 0 : 1;
    if (call->as.call.arg_count != wanted) {
        set_error(sema, call->line, call->column, "expected %zu arguments, got %zu", wanted, call->as.call.arg_count);
        return false;
    }
    if ((is_read || is_write) && !unchecked(sema, callee, is_read ? "reading through a pointer" : "writing through a pointer"))
        return false;
    // shortcut: nothing frees what a pointer points at, so only values that own nothing go through one
    if ((is_read || is_write) && type_owned(elem)) {
        set_error(sema, name.line, name.column, "cannot %s %s through a pointer, it owns memory", is_read ? "read" : "write",
                  type_name(elem));
        return false;
    }

    bool ok = true;
    call->type = is_read ? elem : is_write ? TYPE_VOID : ptr;
    if (!is_read)
        ok = check_value(sema, scope, call->as.call.args[0], is_write ? elem : TYPE_INT);

    callee->type = TYPE_FUNC;
    call->as.call.helper = AST_HELPER_PTR;
    return ok;
}

// a key that only looks something up is read, and a String map takes a str too
static bool check_map_key(Sema *sema, Scope *scope, AstExpr *arg, Type key) {
    if (key != TYPE_STRING)
        return check_value(sema, scope, arg, key);

    if (!check_expr(sema, scope, arg, TYPE_UNKNOWN) || !not_owned_temp(sema, arg))
        return false;
    if (arg->type != TYPE_STR && arg->type != TYPE_STRING) {
        set_error(sema, arg->line, arg->column, "expected str or String, found %s", type_name(arg->type));
        return false;
    }
    return true;
}

// the methods of Map, insert takes the key and the value, the rest only look the key up
static bool check_map_method(Sema *sema, Scope *scope, AstExpr *call, Type map) {
    AstExpr *callee = call->as.call.callee;
    AstExpr *base = callee->as.field.base;
    Token name = callee->as.field.name;
    const TypeInfo *info = type_info(map);
    AstExpr **args = call->as.call.args;

    struct {
        const char *name;
        size_t args;
        bool changes;
    } const methods[] = {
        {"insert", 2, true}, {"get", 1, false},  {"contains", 1, false},
        {"remove", 1, true}, {"keys", 0, false}, {"clear", 0, true},
    };

    size_t found = sizeof(methods) / sizeof(methods[0]);
    for (size_t i = 0; i < sizeof(methods) / sizeof(methods[0]); i++) {
        if (is_word(name, methods[i].name))
            found = i;
    }
    if (found == sizeof(methods) / sizeof(methods[0])) {
        set_error(sema, name.line, name.column, "no method '%.*s' in %s", (int)name.length, name.start, type_name(map));
        return false;
    }
    if (call->as.call.arg_count != methods[found].args) {
        set_error(sema, call->line, call->column, "expected %zu arguments, got %zu", methods[found].args,
                  call->as.call.arg_count);
        return false;
    }

    bool changes = methods[found].changes;
    if (changes ? !check_place(sema, scope, base, PLACE_METHOD) : !not_owned_temp(sema, base))
        return false;

    bool ok = true;
    call->type = TYPE_VOID;
    if (is_word(name, "insert")) {
        ok = check_value(sema, scope, args[0], info->key) && check_vec_item(sema, scope, args[1], info->elem);
    } else if (is_word(name, "get")) {
        // shortcut: get copies the value out, an owned one would need a reference to come back
        if (type_owned(info->elem)) {
            set_error(sema, name.line, name.column, "cannot get a %s out of %s, use map[key] or remove",
                      type_name(info->elem), type_name(map));
            return false;
        }
        ok = check_map_key(sema, scope, args[0], info->key);
        call->type = type_option(info->elem);
    } else if (is_word(name, "contains")) {
        ok = check_map_key(sema, scope, args[0], info->key);
        call->type = TYPE_BOOL;
    } else if (is_word(name, "remove")) {
        ok = check_map_key(sema, scope, args[0], info->key);
        call->type = type_option(info->elem);
    } else if (is_word(name, "keys")) {
        call->type = type_vec(info->key);
    }

    if (call->type == TYPE_UNKNOWN) {
        set_error(sema, call->line, call->column, "out of memory");
        return false;
    }

    callee->type = TYPE_FUNC;
    call->as.call.helper = AST_HELPER_MAP;
    return ok && check_borrows(sema, scope, call, changes);
}

// Vec.new() takes its type from where it goes, Vec.from(array) from the array
static bool check_vec_static(Sema *sema, Scope *scope, AstExpr *call, Type expected) {
    AstExpr *callee = call->as.call.callee;
    Token name = callee->as.field.name;
    const TypeInfo *hint = type_kind(expected) == TYPE_KIND_VEC ? type_info(expected) : NULL;
    size_t wanted = is_word(name, "new") ? 0 : is_word(name, "from") ? 1 : 2;

    if (wanted == 2) {
        set_error(sema, name.line, name.column, "no method '%.*s' in Vec", (int)name.length, name.start);
        return false;
    }
    if (call->as.call.arg_count != wanted) {
        set_error(sema, call->line, call->column, "expected %zu arguments, got %zu", wanted, call->as.call.arg_count);
        return false;
    }

    callee->type = TYPE_FUNC;
    call->as.call.helper = AST_HELPER_VEC;
    if (wanted == 0) {
        if (!hint) {
            set_error(sema, call->line, call->column, "cannot infer the type of Vec.new(), write the Vec type out");
            return false;
        }
        call->type = expected;
        return true;
    }

    // an array literal learns its item type from the vec it goes into
    AstExpr *arg = call->as.call.args[0];
    Type array_hint = TYPE_UNKNOWN;
    uint64_t length = arg->kind == AST_EXPR_ARRAY ? arg->as.array.count : 0;
    if (hint && arg->kind == AST_EXPR_ARRAY && arg->as.array.is_repeat &&
        !lexer_int_value(arg->as.array.repeat_count, &length))
        length = 0;
    if (hint && arg->kind == AST_EXPR_ARRAY)
        array_hint = type_array(hint->elem, length);

    if (!check_expr(sema, scope, arg, array_hint))
        return false;
    if (type_kind(arg->type) != TYPE_KIND_ARRAY) {
        set_error(sema, arg->line, arg->column, "Vec.from needs an array, found %s", type_name(arg->type));
        return false;
    }
    if (!take(sema, scope, arg) || !not_kept_ref(sema, arg))
        return false;

    call->type = type_vec(type_info(arg->type)->elem);
    if (call->type == TYPE_UNKNOWN) {
        set_error(sema, call->line, call->column, "out of memory");
        return false;
    }
    return true;
}

// methods of a generic type are copied for each of its copies the first time one is called
static Symbol *find_method_for(Sema *sema, Scope *scope, Type owner, Token name) {
    Symbol *method = find_method(scope, owner, name);
    const TypeInfo *info = type_info(owner);
    if (method || !info || !info->origin)
        return method;

    const GenericImpl *impl;
    AstStmt *origin = generic_impl_method(sema->generics, info->origin, name, &impl);
    if (!origin)
        return NULL;

    Instance *instance = instance_func(sema, origin, info->args, info->arg_count, owner, impl->impl->as.impl.type_params);
    return instance ? &instance->symbol : NULL;
}

// out is left null when the call was a helper and is checked already
static bool check_method_callee(Sema *sema, Scope *scope, AstExpr *call, Type expected, Symbol **out) {
    AstExpr *callee = call->as.call.callee;
    AstExpr *base = callee->as.field.base;
    Token name = callee->as.field.name;
    Symbol *type_symbol = base->kind == AST_EXPR_IDENT ? lookup_ident(sema, scope, base) : NULL;
    bool is_static = type_symbol && type_symbol->is_type;

    if (!is_static && (!check_expr(sema, scope, base, TYPE_UNKNOWN) || !auto_deref(sema, &callee->as.field.base)))
        return false;
    base = callee->as.field.base;

    // Stack.new() on a generic Stack takes its types from where the result goes
    Type owner = is_static ? type_symbol->type : base->type;
    if (is_static && type_symbol->generic &&
        !expected_instance(sema, type_symbol, expected, base->line, base->column, &owner))
        return false;
    TypeKind kind = type_kind(owner);
    if (!is_static && kind == TYPE_KIND_ENUM && type_info(owner)->generic) {
        *out = NULL;
        return check_helper(sema, scope, call, type_info(owner));
    }
    if (!is_static && kind == TYPE_KIND_VEC) {
        *out = NULL;
        return check_vec_method(sema, scope, call, owner);
    }
    if (!is_static && kind == TYPE_KIND_MAP) {
        *out = NULL;
        return check_map_method(sema, scope, call, owner);
    }
    if (!is_static && kind == TYPE_KIND_PTR) {
        *out = NULL;
        return check_ptr_method(sema, scope, call, owner);
    }
    // a str has the String methods that only read
    bool is_text = !is_static && owner == TYPE_STR;
    bool has_methods = kind == TYPE_KIND_STRUCT || kind == TYPE_KIND_ENUM || owner == TYPE_STRING || is_text;
    Symbol *method = has_methods ? find_method_for(sema, scope, is_text ? TYPE_STRING : owner, name) : NULL;
    if (sema->had_error)
        return false;
    if (method && is_text && (!method->has_self || method->self_mutable))
        method = NULL;
    if (!method) {
        set_error(sema, name.line, name.column, "no method '%.*s' in %s", (int)name.length, name.start, type_name(owner));
        return false;
    }

    if (is_static && method->has_self) {
        set_error(sema, name.line, name.column, "method '%.*s' needs a %s value to call it on",
                  (int)name.length, name.start, type_name(owner));
        return false;
    }

    if (!is_static && !method->has_self) {
        set_error(sema, name.line, name.column, "method '%.*s' has no self, call it as %s.%.*s",
                  (int)name.length, name.start, type_name(owner), (int)name.length, name.start);
        return false;
    }

    // a mut self method changes the receiver, so it has to be a mutable place. a plain self takes it
    if (method->self_mutable && !check_place(sema, scope, base, PLACE_METHOD))
        return false;
    // runtime methods and &self only read the receiver, so it stays where it is
    bool reads = !method->decl || method->self_ref;
    if (!is_static && !method->self_mutable && reads && !not_owned_temp(sema, base))
        return false;
    if (!is_static && !method->self_mutable && !reads && !take(sema, scope, base))
        return false;

    callee->type = TYPE_FUNC;
    *out = method;
    return true;
}

// slot holds the argument, a reference to text is looked through
static bool check_text(Sema *sema, Scope *scope, AstExpr **slot, Type expected) {
    if (!check_expr(sema, scope, *slot, expected))
        return false;
    const TypeInfo *ref = type_kind((*slot)->type) == TYPE_KIND_REF ? type_info((*slot)->type) : NULL;
    if (ref && (ref->elem == TYPE_STR || ref->elem == TYPE_STRING) && !auto_deref(sema, slot))
        return false;
    AstExpr *arg = *slot;

    // a fresh String is dropped right after the call, lowering takes care of it
    if (arg->type == TYPE_STRING)
        return true;

    if (expected != TYPE_UNKNOWN && arg->type != expected) {
        set_error(sema, arg->line, arg->column, "expected %s, found %s", type_name(expected), type_name(arg->type));
        return false;
    }
    return arg->type == TYPE_STR || take(sema, scope, arg);
}

// the variable a place lives in, null for anything else
static AstExpr *place_root(AstExpr *expr) {
    switch (expr->kind) {
        case AST_EXPR_IDENT: return expr->as.ident.is_variant ? NULL : expr;
        case AST_EXPR_FIELD: return expr->as.field.is_variant ? NULL : place_root(expr->as.field.base);
        case AST_EXPR_INDEX: return place_root(expr->as.index.base);
        case AST_EXPR_DEREF: return place_root(expr->as.deref.operand);
        default: return NULL;
    }
}

typedef enum {
    USE_SHARED,
    USE_MUT,
    USE_MOVE
} UseKind;

typedef struct {
    Symbol *root;
    UseKind kind;
    const AstExpr *at;
} Use;

// a receiver that is not moved is looked at for the whole call, like a & argument
static Use use_of(Scope *scope, AstExpr *arg, bool is_receiver, bool receiver_mut) {
    Use use = {.at = arg};
    AstExpr *root = NULL;
    if (is_receiver && receiver_mut) {
        root = place_root(arg);
        use.kind = USE_MUT;
    } else if (arg->kind == AST_EXPR_REF) {
        root = place_root(arg->as.ref.operand);
        use.kind = arg->as.ref.is_mut ? USE_MUT : USE_SHARED;
    } else if ((arg->kind == AST_EXPR_IDENT && arg->as.ident.is_move) ||
               (arg->kind == AST_EXPR_FIELD && arg->as.field.is_move)) {
        root = place_root(arg);
        use.kind = USE_MOVE;
    } else if (is_receiver) {
        root = place_root(arg);
        use.kind = USE_SHARED;
    }
    use.root = root ? lookup(scope, root->as.ident.name) : NULL;
    return use;
}

// references live for one call, so two uses of the same variable in it are the only way they can clash
static bool check_borrows(Sema *sema, Scope *scope, AstExpr *expr, bool receiver_mut) {
    AstExpr *callee = expr->as.call.callee;
    size_t count = expr->as.call.arg_count;
    Use *uses = calloc(count + 1, sizeof(Use));
    if (!uses) {
        set_error(sema, expr->line, expr->column, "out of memory");
        return false;
    }

    size_t used = 0;
    if (callee->kind == AST_EXPR_FIELD && callee->type == TYPE_FUNC)
        uses[used++] = use_of(scope, callee->as.field.base, true, receiver_mut);
    for (size_t i = 0; i < count; i++)
        uses[used++] = use_of(scope, expr->as.call.args[i], false, false);

    bool ok = true;
    for (size_t i = 0; ok && i < used; i++) {
        for (size_t j = i + 1; ok && j < used; j++) {
            Use a = uses[i];
            Use b = uses[j];
            if (!a.root || a.root != b.root || (a.kind == USE_SHARED && b.kind == USE_SHARED))
                continue;

            Token name = a.root->name;
            const char *message = a.kind == USE_MOVE || b.kind == USE_MOVE ? "cannot move '%.*s' while it is borrowed"
                                  : a.kind == USE_MUT && b.kind == USE_MUT
                                      ? "cannot borrow '%.*s' as mutable more than once in a call"
                                      : "cannot borrow '%.*s' as mutable while it is also borrowed";
            set_error(sema, b.at->line, b.at->column, message, (int)name.length, name.start);
            if (a.kind == USE_MOVE || b.kind == USE_MOVE)
                set_help(sema, "the call would still look at '%.*s' after it moved, lend it with & instead", (int)name.length,
                         name.start);
            else
                set_help(sema, "one call can change '%.*s' or look at it, not both, copy what it reads into a variable first",
                         (int)name.length, name.start);
            ok = false;
        }
    }

    free(uses);
    return ok;
}

// the values were checked before their types were known, so moving them out happens here
static bool expect_checked(Sema *sema, Scope *scope, AstExpr *value, Type expected) {
    if (value->type != expected && value->type != TYPE_UNKNOWN) {
        set_error(sema, value->line, value->column, "expected %s, found %s", type_name(expected), type_name(value->type));
        return false;
    }
    return take(sema, scope, value);
}

// the type parameters come from the expected result and the arguments, each argument is checked once
static bool check_generic_call(Sema *sema, Scope *scope, AstExpr *expr, Type expected, AstStmt *origin) {
    size_t count = origin->as.func_decl.type_param_count;
    const Token *params = origin->as.func_decl.type_params;
    size_t arg_count = expr->as.call.arg_count;
    if (arg_count != origin->as.func_decl.param_count) {
        set_error(sema, expr->line, expr->column, "expected %zu arguments, got %zu", origin->as.func_decl.param_count,
                  arg_count);
        return false;
    }

    Type *args = calloc(count, sizeof(Type));
    if (!args) {
        set_error(sema, expr->line, expr->column, "out of memory");
        return false;
    }

    // a clash with the expected type is reported later as a plain mismatch
    bool ok = true;
    if (origin->as.func_decl.has_return_type && expected != TYPE_UNKNOWN) {
        Type *guess = calloc(count, sizeof(Type));
        Sema quiet = *sema;
        if (guess && unify(&quiet, origin->as.func_decl.return_type, expected, params, count, guess, expr))
            memcpy(args, guess, count * sizeof(Type));
        free(guess);
    }

    for (size_t i = 0; ok && i < arg_count; i++) {
        AstExpr *arg = expr->as.call.args[i];
        const AstType *pattern = origin->as.func_decl.params[i].type;
        Type hint;
        ok = pattern_hint(sema, origin, pattern, params, count, args, &hint) && check_expr(sema, scope, arg, hint) &&
             unify(sema, pattern, arg->type, params, count, args, arg);
    }

    Instance *instance = NULL;
    ok = ok && all_inferred(sema, expr, params, count, args) &&
         (instance = instance_func(sema, origin, args, count, TYPE_UNKNOWN, params)) != NULL;
    free(args);

    for (size_t i = 0; ok && i < arg_count; i++)
        ok = expect_checked(sema, scope, expr->as.call.args[i], instance->symbol.param_types[i]);
    if (!ok || !check_borrows(sema, scope, expr, false))
        return false;

    expr->as.call.callee->type = TYPE_FUNC;
    expr->as.call.target = instance->decl;
    expr->type = instance->symbol.return_type;
    return true;
}

static bool check_cast(Sema *sema, Scope *scope, AstExpr *expr);

// a String or a str parameter handed to a user function's str, settled once every body is checked
static bool lend(Sema *sema, Scope *scope, const AstExpr *arg, const AstParam *param) {
    bool *by = NULL;
    if (arg->kind == AST_EXPR_IDENT && arg->type == TYPE_STR && !arg->as.ident.is_variant) {
        Symbol *symbol = lookup_ident(sema, scope, arg);
        if (!symbol || !(by = symbol->kept))
            return true;
    } else if (arg->type != TYPE_STRING) {
        return true;
    }

    SemaGenerics *generics = sema->generics;
    if (generics->lend_count == generics->lend_capacity) {
        size_t new_cap = generics->lend_capacity == 0 ? 8 : generics->lend_capacity * 2;
        Lend *grown = realloc(generics->lends, new_cap * sizeof(Lend));
        if (!grown) {
            set_error(sema, arg->line, arg->column, "out of memory");
            return false;
        }
        generics->lends = grown;
        generics->lend_capacity = new_cap;
    }
    generics->lends[generics->lend_count++] = (Lend){param, by, arg->line, arg->column, sema->module};
    return true;
}

// a function that hands its str on to one that keeps it keeps it too, then every lent String is checked
static bool check_lends(Sema *sema) {
    SemaGenerics *generics = sema->generics;
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < generics->lend_count; i++) {
            Lend *lend = &generics->lends[i];
            if (lend->by && lend->param->kept && !*lend->by) {
                *lend->by = true;
                changed = true;
            }
        }
    }

    bool ok = true;
    for (size_t i = 0; i < generics->lend_count; i++) {
        const Lend *lend = &generics->lends[i];
        if (lend->by || !lend->param->kept)
            continue;
        Token name = lend->param->name;
        sema->module = lend->module;
        sema->had_error = false;
        set_error(sema, lend->line, lend->column, "'%.*s' is kept by the function, pass a str or make it take String",
                  (int)name.length, name.start);
        set_help(sema, "the function keeps the str after it returns, a lent String would be freed under it");
        ok = false;
    }
    sema->had_error = !ok;
    return ok;
}

// what asm can pass through a register
static bool register_sized(Type type) {
    return is_numeric(type) || type == TYPE_BOOL || type == TYPE_CHAR || type_kind(type) == TYPE_KIND_PTR;
}

// asm("template", "constraints", values...), the constraints say "=r" for the result, "r" per value and "~{memory}"
static bool check_asm(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    size_t count = expr->as.call.arg_count;
    if (!unchecked(sema, expr, "asm"))
        return false;
    if (count < 2) {
        set_error(sema, expr->line, expr->column, "asm takes a template and constraints, like `asm(\"hlt\", \"\")`");
        return false;
    }
    for (size_t i = 0; i < 2; i++) {
        AstExpr *text = expr->as.call.args[i];
        if (text->kind != AST_EXPR_STRING) {
            set_error(sema, text->line, text->column, "the asm %s has to be a string literal", i == 0 ? "template" : "constraints");
            return false;
        }
        text->type = TYPE_STR;
    }

    Type result = register_sized(expected) ? expected : TYPE_VOID;
    Token constraints = expr->as.call.args[1]->as.literal.token;
    size_t outputs = 0;
    size_t inputs = 0;
    bool start = true;
    for (size_t i = 1; i + 1 < constraints.length; i++) {
        char c = constraints.start[i];
        if (start && (c == '+' || c == '*' || (c == '=' && i + 2 < constraints.length && constraints.start[i + 1] == '*'))) {
            set_error(sema, expr->line, expr->column, "asm constraints with '+' or '*' are not supported");
            set_help(sema, "take the result with \"=r\" and pass the value in with a tied input like \"0\"");
            return false;
        }
        if (start && c == '=')
            outputs++;
        else if (start && c != '~' && c != ',')
            inputs++;
        start = c == ',';
    }
    if (outputs != (result != TYPE_VOID)) {
        set_error(sema, expr->line, expr->column, result != TYPE_VOID ? "asm with a result needs one \"=\" constraint"
                                                                         : "asm with an \"=\" constraint needs a result");
        if (result == TYPE_VOID)
            set_help(sema, "give it a type, like `value: u64 = asm(...);`");
        return false;
    }
    if (inputs != count - 2) {
        set_error(sema, expr->line, expr->column, "asm constraints take %zu values, got %zu", inputs, count - 2);
        return false;
    }

    for (size_t i = 2; i < count; i++) {
        AstExpr *arg = expr->as.call.args[i];
        if (!check_value(sema, scope, arg, TYPE_UNKNOWN))
            return false;
        if (!register_sized(arg->type)) {
            set_error(sema, arg->line, arg->column, "asm takes numbers, bool, char and pointers, not %s", type_name(arg->type));
            return false;
        }
    }
    expr->type = result;
    return true;
}

static bool check_call(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    // i32(x) and the other sized names convert like int(x), they are only names so the parser sees a call
    AstExpr *callee_name = expr->as.call.callee;
    Type sized;
    if (callee_name->kind == AST_EXPR_IDENT && !callee_name->as.ident.has_module &&
        !lookup(scope, callee_name->as.ident.name) && type_from_word(callee_name->as.ident.name, &sized) &&
        expr->as.call.arg_count == 1) {
        Token target = callee_name->as.ident.name;
        AstExpr *value = expr->as.call.args[0];
        free(expr->as.call.args);
        ast_expr_free(callee_name);
        memset(&expr->as, 0, sizeof(expr->as));
        expr->kind = AST_EXPR_CAST;
        expr->as.cast.target = target;
        expr->as.cast.value = value;
        return check_cast(sema, scope, expr);
    }

    AstExpr *callee = expr->as.call.callee;
    Symbol *symbol = callee->kind == AST_EXPR_IDENT ? lookup_ident(sema, scope, callee) : NULL;

    // Some, Ok and Err are builtin variants unless the program has its own
    if (callee->kind == AST_EXPR_IDENT && !symbol) {
        Token name = callee->as.ident.name;
        if (is_word(name, "Some") || is_word(name, "Ok") || is_word(name, "Err"))
            return check_builtin_variant(sema, scope, expr, expected);
    }

    // Vec.new(), Vec.from(...) and Map.new() unless the program has its own Vec or Map
    AstExpr *static_base = callee->kind == AST_EXPR_FIELD ? callee->as.field.base : NULL;
    bool builtin_base = static_base && static_base->kind == AST_EXPR_IDENT && !lookup_ident(sema, scope, static_base);
    if (builtin_base && is_word(static_base->as.ident.name, "Vec"))
        return check_vec_static(sema, scope, expr, expected);
    if (builtin_base && is_word(static_base->as.ident.name, "Map")) {
        Token name = callee->as.field.name;
        if (!is_word(name, "new") || expr->as.call.arg_count != 0 || type_kind(expected) != TYPE_KIND_MAP) {
            set_error(sema, expr->line, expr->column, is_word(name, "new") && expr->as.call.arg_count == 0
                                                          ? "cannot infer the type of Map.new(), write the Map type out"
                                                          : "Map only has new()");
            return false;
        }
        callee->type = TYPE_FUNC;
        expr->as.call.helper = AST_HELPER_MAP;
        expr->type = expected;
        return true;
    }

    Symbol *enum_type = callee->kind == AST_EXPR_FIELD ? enum_symbol(sema, scope, callee->as.field.base) : NULL;
    uint32_t unused;
    if (enum_type && !enum_type->generic && find_variant(type_info(enum_type->type), callee->as.field.name, &unused))
        return check_variant_call(sema, scope, expr, enum_type->type, false);

    // Tree.Node(1, leaf) finds its types in the values unless the expected type already says
    const AstVariant *variant = enum_type && enum_type->generic ? template_variant(enum_type->generic, callee->as.field.name) : NULL;
    if (variant) {
        Type type;
        if (type_info(expected) && type_info(expected)->origin == enum_type->generic)
            return check_variant_call(sema, scope, expr, expected, false);
        if (expr->as.call.arg_count != variant->count) {
            set_error(sema, expr->line, expr->column, "variant '%.*s' takes %zu values, got %zu", (int)variant->name.length,
                      variant->name.start, variant->count, expr->as.call.arg_count);
            return false;
        }
        return infer_from_values(sema, scope, expr->as.call.args, (const AstType *const *)variant->types,
                                 variant->count, enum_type->generic, expr, &type) &&
               check_variant_call(sema, scope, expr, type, true);
    }

    if (callee->kind == AST_EXPR_FIELD) {
        if (!check_method_callee(sema, scope, expr, expected, &symbol))
            return false;
        if (!symbol)
            return true;
    } else if (symbol && symbol->type == TYPE_FUNC && symbol->generic) {
        return check_generic_call(sema, scope, expr, expected, symbol->generic);
    } else if (symbol && symbol->type == TYPE_FUNC) {
        callee->type = TYPE_FUNC;
    } else {
        if (!check_expr(sema, scope, callee, TYPE_UNKNOWN))
            return false;
        set_error(sema, callee->line, callee->column, "only functions can be called");
        return false;
    }

    expr->as.call.target = symbol->decl;

    if (symbol->decl && symbol->decl->as.func_decl.is_extern && !symbol->decl->as.func_decl.body) {
        char what[160];
        Token name = symbol->decl->as.func_decl.name;
        snprintf(what, sizeof(what), "calling extern '%.*s'", (int)name.length, name.start);
        if (!unchecked(sema, callee, what))
            return false;
    }
    if (!symbol->decl && callee->kind == AST_EXPR_IDENT && is_word(callee->as.ident.name, "from_c") &&
        !unchecked(sema, callee, "from_c"))
        return false;
    // the bytes of a str or String in place, for code that hands text to a device
    if (!symbol->decl && symbol->owner == TYPE_STRING && callee->kind == AST_EXPR_FIELD &&
        is_word(callee->as.field.name, "as_ptr") && !unchecked(sema, callee, "as_ptr"))
        return false;

    // anything print can show, a String is only read
    if (symbol->is_to_string) {
        if (expr->as.call.arg_count != 1) {
            set_error(sema, expr->line, expr->column, "expected 1 arguments, got %zu", expr->as.call.arg_count);
            return false;
        }

        if (!check_text(sema, scope, &expr->as.call.args[0], TYPE_UNKNOWN))
            return false;
        AstExpr *arg = expr->as.call.args[0];
        if (type_kind(arg->type) != TYPE_KIND_BASIC || arg->type == TYPE_VOID || arg->type == TYPE_FUNC) {
            set_error(sema, arg->line, arg->column, "cannot turn %s into a string", type_name(arg->type));
            return false;
        }

        expr->type = TYPE_STRING;
        return true;
    }

    if (symbol->is_math) {
        size_t wanted = is_word(callee->as.ident.name, "abs") ? 1 : 2;
        if (expr->as.call.arg_count != wanted) {
            set_error(sema, expr->line, expr->column, "expected %zu arguments, got %zu", wanted, expr->as.call.arg_count);
            return false;
        }

        // the first argument picks the type, so min(x, 1) makes the 1 whatever x is
        AstExpr *first = expr->as.call.args[0];
        if (!check_value(sema, scope, first, is_numeric(expected) ? expected : TYPE_UNKNOWN))
            return false;
        if (!is_numeric(first->type)) {
            set_error(sema, first->line, first->column, "expected a number, found %s", type_name(first->type));
            return false;
        }
        // wrapping_add and the others go around instead of panicking, which only means something for integers
        if (!type_is_integer(first->type) && callee->as.ident.name.length > 9 && memcmp(callee->as.ident.name.start, "wrapping_", 9) == 0) {
            set_error(sema, first->line, first->column, "expected an integer, found %s", type_name(first->type));
            return false;
        }
        if (wanted == 2 && !check_value(sema, scope, expr->as.call.args[1], first->type))
            return false;

        expr->type = first->type;
        return true;
    }

    if (symbol->is_box) {
        if (expr->as.call.arg_count != 1) {
            set_error(sema, expr->line, expr->column, "expected 1 arguments, got %zu", expr->as.call.arg_count);
            return false;
        }

        AstExpr *arg = expr->as.call.args[0];
        Type hint = type_kind(expected) == TYPE_KIND_BOX ? type_info(expected)->elem : TYPE_UNKNOWN;
        if (!check_value(sema, scope, arg, hint))
            return false;
        if (arg->type == TYPE_VOID) {
            set_error(sema, arg->line, arg->column, "cannot box a void value");
            return false;
        }
        if (!not_kept_ref(sema, arg))
            return false;

        expr->type = type_box(arg->type);
        if (expr->type == TYPE_UNKNOWN) {
            set_error(sema, expr->line, expr->column, "out of memory");
            return false;
        }
        return true;
    }

    // ptr_from(address) makes the pointer the result goes to, like `p: *u16 = ptr_from(0xb8000);`
    if (!symbol->decl && is_word(callee->as.ident.name, "ptr_from")) {
        if (expr->as.call.arg_count != 1) {
            set_error(sema, expr->line, expr->column, "expected 1 arguments, got %zu", expr->as.call.arg_count);
            return false;
        }
        if (type_kind(expected) != TYPE_KIND_PTR) {
            set_error(sema, expr->line, expr->column, "ptr_from has to know which pointer to make");
            set_help(sema, "give the result a pointer type, like `p: *u8 = ptr_from(address);`");
            return false;
        }
        if (!check_value(sema, scope, expr->as.call.args[0], TYPE_UINT))
            return false;
        expr->type = expected;
        return true;
    }

    if (!symbol->decl && is_word(callee->as.ident.name, "asm"))
        return check_asm(sema, scope, expr, expected);

    // is_null(p) takes a pointer to anything
    if (!symbol->decl && is_word(callee->as.ident.name, "is_null")) {
        if (expr->as.call.arg_count != 1) {
            set_error(sema, expr->line, expr->column, "expected 1 arguments, got %zu", expr->as.call.arg_count);
            return false;
        }
        AstExpr *arg = expr->as.call.args[0];
        if (!check_value(sema, scope, arg, TYPE_UNKNOWN))
            return false;
        if (type_kind(arg->type) != TYPE_KIND_PTR) {
            set_error(sema, arg->line, arg->column, "expected a pointer, found %s", type_name(arg->type));
            return false;
        }
        expr->type = TYPE_BOOL;
        return true;
    }

    if (symbol->is_len) {
        if (expr->as.call.arg_count != 1) {
            set_error(sema, expr->line, expr->column, "expected 1 arguments, got %zu", expr->as.call.arg_count);
            return false;
        }

        if (!check_expr(sema, scope, expr->as.call.args[0], TYPE_UNKNOWN) ||
            !not_owned_temp(sema, expr->as.call.args[0]) || !auto_deref(sema, &expr->as.call.args[0]))
            return false;
        AstExpr *arg = expr->as.call.args[0];
        TypeKind kind = type_kind(arg->type);
        if (!is_sequence(arg->type) && arg->type != TYPE_STR && arg->type != TYPE_STRING && kind != TYPE_KIND_VEC &&
            kind != TYPE_KIND_MAP) {
            set_error(sema, arg->line, arg->column, "len needs an array, slice, Vec, Map or string, found %s",
                      type_name(arg->type));
            return false;
        }

        expr->type = TYPE_INT;
        return true;
    }

    if (!symbol->is_variadic && expr->as.call.arg_count != symbol->param_count) {
        set_error(
            sema,
            expr->line,
            expr->column,
            "expected %zu arguments, got %zu",
            symbol->param_count,
            expr->as.call.arg_count
        );
        return false;
    }

    for (size_t i = 0; i < expr->as.call.arg_count; i++) {
        AstExpr *arg = expr->as.call.args[i];
        Type expected_arg = symbol->is_variadic ? TYPE_UNKNOWN : symbol->param_types[i];

        // builtins never keep what they read, so a String given for text is lent, not moved
        bool reads_text = symbol->is_variadic || expected_arg == TYPE_STR;
        if (reads_text ? !check_text(sema, scope, &expr->as.call.args[i], expected_arg)
                       : !check_value(sema, scope, arg, expected_arg))
            return false;
        arg = expr->as.call.args[i];
        if (symbol->decl && expected_arg == TYPE_STR && !lend(sema, scope, arg, &symbol->decl->as.func_decl.params[i]))
            return false;

        // print shows what a reference points at
        if (symbol->is_variadic && type_kind(arg->type) == TYPE_KIND_REF) {
            if (!auto_deref(sema, &expr->as.call.args[i]))
                return false;
            arg = expr->as.call.args[i];
        }

        if (arg->type == TYPE_VOID) {
            set_error(sema, arg->line, arg->column, "cannot pass void value");
            return false;
        }

        // print is the only variadic builtin and only knows the basic types
        if (symbol->is_variadic && type_kind(arg->type) != TYPE_KIND_BASIC) {
            set_error(sema, arg->line, arg->column, "cannot print %s", type_name(arg->type));
            return false;
        }
    }

    if (!check_borrows(sema, scope, expr, symbol->self_mutable))
        return false;

    expr->type = symbol->return_type;
    return true;
}

static bool convertible(Type from, Type to) {
    if (from == to)
        return true;

    // an int to char conversion is checked when the program runs
    if (to == TYPE_CHAR)
        return type_is_integer(from);

    // an address is a uint, ptr_from turns it back
    if (type_kind(from) == TYPE_KIND_PTR)
        return to == TYPE_UINT;

    bool from_ok = is_numeric(from) || from == TYPE_BOOL || from == TYPE_CHAR;
    return from_ok && is_numeric(to);
}

static bool check_cast(Sema *sema, Scope *scope, AstExpr *expr) {
    Type target;
    if (!resolve_name(sema, scope, expr->as.cast.target, &target))
        return false;

    // uint(f) is where function f starts, for tables the cpu reads like an idt
    AstExpr *value = expr->as.cast.value;
    Symbol *func = value->kind == AST_EXPR_IDENT && target == TYPE_UINT ? lookup_ident(sema, scope, value) : NULL;
    if (func && func->type == TYPE_FUNC && func->decl) {
        if (func->generic) {
            set_error(sema, value->line, value->column, "generic function '%.*s' has no address", (int)func->name.length,
                      func->name.start);
            return false;
        }
        expr->as.cast.func = func->decl;
        value->type = TYPE_FUNC;
        expr->type = TYPE_UINT;
        return true;
    }

    if (!check_expr(sema, scope, value, TYPE_UNKNOWN))
        return false;

    if (!convertible(value->type, target)) {
        set_error(sema, expr->line, expr->column, "cannot convert %s to %s", type_name(value->type), type_name(target));
        return false;
    }

    expr->type = target;
    return true;
}

// the expected array type tells literals inside what to become, like [0; 4] for [uint; 4]
static bool check_array(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    const TypeInfo *hint = type_kind(expected) == TYPE_KIND_ARRAY ? type_info(expected) : NULL;
    Type elem = hint ? hint->elem : TYPE_UNKNOWN;
    size_t count = expr->as.array.count;

    if (count == 0 && !hint) {
        set_error(sema, expr->line, expr->column, "cannot infer the type of an empty array");
        return false;
    }

    for (size_t i = 0; i < count; i++) {
        AstExpr *item = expr->as.array.items[i];
        if (!check_value(sema, scope, item, elem))
            return false;

        if (item->type == TYPE_VOID) {
            set_error(sema, item->line, item->column, "cannot put a void value in an array");
            return false;
        }
        elem = item->type;
    }

    uint64_t length = count;
    if (expr->as.array.is_repeat && !array_length(sema, expr->as.array.repeat_count, &length))
        return false;
    return array_type(sema, expr->line, expr->column, elem, length, &expr->type);
}

// an index or a slice bound
static bool check_position(Sema *sema, Scope *scope, AstExpr *index) {
    if (!check_expr(sema, scope, index, TYPE_INT))
        return false;

    if (index->type != TYPE_INT && index->type != TYPE_UINT) {
        set_error(sema, index->line, index->column, "index must be int or uint, found %s", type_name(index->type));
        return false;
    }
    return true;
}

static bool check_map_key(Sema *sema, Scope *scope, AstExpr *arg, Type key);

// a place already checked its base on the way down, so it skips that here
static bool check_index(Sema *sema, Scope *scope, AstExpr *expr, bool base_checked) {
    AstExpr *base = expr->as.index.base;
    AstExpr *index = expr->as.index.index;

    if (!base_checked && !check_expr(sema, scope, base, TYPE_UNKNOWN))
        return false;

    if (!not_owned_temp(sema, base))
        return false;

    if (!auto_deref(sema, &expr->as.index.base))
        return false;
    base = expr->as.index.base;

    // m[key] is the value for key and panics when there is none
    if (type_kind(base->type) == TYPE_KIND_MAP) {
        if (!check_map_key(sema, scope, index, type_info(base->type)->key))
            return false;
        expr->type = type_info(base->type)->elem;
        return true;
    }

    if (!is_sequence(base->type) && type_kind(base->type) != TYPE_KIND_VEC) {
        set_error(sema, expr->line, expr->column, "cannot index %s", type_name(base->type));
        return false;
    }

    if (!check_position(sema, scope, index))
        return false;

    expr->type = type_info(base->type)->elem;
    return true;
}

static bool check_slice(Sema *sema, Scope *scope, AstExpr *expr) {
    AstExpr *base = expr->as.slice.base;
    if (!check_expr(sema, scope, base, TYPE_UNKNOWN))
        return false;

    if (!not_owned_temp(sema, base))
        return false;

    if (!auto_deref(sema, &expr->as.slice.base))
        return false;
    base = expr->as.slice.base;
    if (!not_in_packed(sema, base, "slice"))
        return false;

    if (!is_sequence(base->type)) {
        set_error(sema, expr->line, expr->column, "cannot slice %s", type_name(base->type));
        return false;
    }

    // a box can be replaced and a vec can grow, a slice into either would point at freed memory
    for (const AstExpr *step = base; step;) {
        bool heap = (step->kind == AST_EXPR_INDEX && type_kind(step->as.index.base->type) == TYPE_KIND_VEC) ||
                    (step->kind == AST_EXPR_DEREF && type_kind(step->as.deref.operand->type) == TYPE_KIND_BOX);
        if (heap) {
            set_error(sema, expr->line, expr->column, "cannot slice inside a Box or Vec, it may move or be freed");
            return false;
        }
        step = step->kind == AST_EXPR_INDEX ? step->as.index.base
               : step->kind == AST_EXPR_FIELD ? step->as.field.base
               : step->kind == AST_EXPR_DEREF ? step->as.deref.operand
                                              : NULL;
    }

    if ((expr->as.slice.start && !check_position(sema, scope, expr->as.slice.start)) ||
        (expr->as.slice.end && !check_position(sema, scope, expr->as.slice.end)))
        return false;

    return slice_type(sema, expr->line, expr->column, type_info(base->type)->elem, &expr->type);
}

// the field of info closest to name
static void suggest_field(Sema *sema, const TypeInfo *info, Token name) {
    Suggestion suggestion = {.distance = 3};
    for (size_t i = 0; i < info->field_count; i++)
        consider(&suggestion, name, info->field_names[i].start, info->field_names[i].length);
    suggest(sema, &suggestion);
}

static bool find_field(const TypeInfo *info, Token name, uint32_t *out) {
    for (size_t i = 0; i < info->field_count; i++) {
        if (same_name(info->field_names[i], name)) {
            *out = (uint32_t)i;
            return true;
        }
    }
    return false;
}

// Pair { a: 1, b: "x" } finds its types in the field values unless the expected type already says
static bool generic_literal_type(Sema *sema, Scope *scope, AstExpr *expr, const Symbol *symbol, Type expected,
                                 Type *out, bool *prechecked) {
    const TypeInfo *hint = type_info(expected);
    if (hint && hint->origin == symbol->generic) {
        *out = expected;
        return true;
    }

    const AstStmt *origin = symbol->generic;
    size_t count = expr->as.struct_lit.count;
    AstExpr **values = calloc(count + 1, sizeof(AstExpr *));
    const AstType **patterns = calloc(count + 1, sizeof(AstType *));
    bool ok = values && patterns;
    if (!ok)
        set_error(sema, expr->line, expr->column, "out of memory");

    for (size_t i = 0; ok && i < count; i++) {
        Token field = expr->as.struct_lit.fields[i].name;
        values[i] = expr->as.struct_lit.fields[i].value;
        for (size_t f = 0; f < origin->as.struct_decl.count; f++) {
            if (same_name(origin->as.struct_decl.fields[f].name, field))
                patterns[i] = origin->as.struct_decl.fields[f].type;
        }
        if (!patterns[i]) {
            set_error(sema, field.line, field.column, "no field '%.*s' in %.*s", (int)field.length, field.start,
                      (int)symbol->name.length, symbol->name.start);
            ok = false;
        }
    }

    ok = ok && infer_from_values(sema, scope, values, patterns, count, origin, expr, out);
    *prechecked = true;
    free(values);
    free(patterns);
    return ok;
}

static bool check_struct_literal(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    Token name = expr->as.struct_lit.name;
    Symbol *symbol = expr->as.struct_lit.has_module ? lookup_in(sema, expr->as.struct_lit.module, name)
                                                    : lookup(scope, name);
    if (!symbol && expr->as.struct_lit.has_module)
        return false;
    bool is_template = symbol && symbol->is_type && symbol->generic && symbol->generic->kind == AST_STMT_STRUCT_DECL;

    if (!symbol || !symbol->is_type || (!is_template && type_kind(symbol->type) != TYPE_KIND_STRUCT)) {
        set_error(sema, name.line, name.column, "unknown struct '%.*s'", (int)name.length, name.start);
        return false;
    }

    Type type = symbol->type;
    bool prechecked = false;
    if (is_template && !generic_literal_type(sema, scope, expr, symbol, expected, &type, &prechecked))
        return false;

    const TypeInfo *info = type_info(type);
    size_t count = expr->as.struct_lit.count;

    for (size_t i = 0; i < count; i++) {
        AstFieldInit *init = &expr->as.struct_lit.fields[i];
        Token field = init->name;

        if (!find_field(info, field, &init->index)) {
            set_error(sema, field.line, field.column, "no field '%.*s' in %s", (int)field.length, field.start, info->name);
            suggest_field(sema, info, field);
            return false;
        }

        for (size_t j = 0; j < i; j++) {
            if (expr->as.struct_lit.fields[j].index == init->index) {
                set_error(sema, field.line, field.column, "field '%.*s' is given twice", (int)field.length, field.start);
                return false;
            }
        }

        Type field_type = info->field_types[init->index];
        if (prechecked ? !expect_checked(sema, scope, init->value, field_type)
                       : !check_value(sema, scope, init->value, field_type))
            return false;
    }

    // every field was found once, so a short count means some are missing
    for (size_t f = 0; count < info->field_count && f < info->field_count; f++) {
        bool given = false;
        for (size_t i = 0; i < count; i++)
            given = given || expr->as.struct_lit.fields[i].index == f;

        if (!given) {
            Token field = info->field_names[f];
            set_error(sema, expr->line, expr->column, "missing field '%.*s' in %s", (int)field.length, field.start, info->name);
            return false;
        }
    }

    expr->type = type;
    return true;
}

// like check_index, a place already checked its base
static bool check_field(Sema *sema, Scope *scope, AstExpr *expr, bool base_checked, Type expected) {
    AstExpr *base = expr->as.field.base;
    Token name = expr->as.field.name;

    // Shape.Empty is a variant without values
    Symbol *enum_type = base_checked ? NULL : enum_symbol(sema, scope, base);
    if (enum_type) {
        uint32_t variant;
        Type type = enum_type->type;
        if (enum_type->generic && !expected_instance(sema, enum_type, expected, expr->line, expr->column, &type))
            return false;
        if (!check_variant_name(sema, type, name, &variant))
            return false;

        uint32_t size = type_info(type)->variant_sizes[variant];
        if (size > 0) {
            set_error(sema, name.line, name.column, "variant '%.*s' takes %u values, use %.*s.%.*s(...)",
                      (int)name.length, name.start, size, (int)enum_type->name.length, enum_type->name.start,
                      (int)name.length, name.start);
            return false;
        }

        expr->as.field.is_variant = true;
        expr->as.field.index = variant;
        expr->type = type;
        return true;
    }

    if (!base_checked && !check_expr(sema, scope, base, TYPE_UNKNOWN))
        return false;

    if (!not_owned_temp(sema, base))
        return false;

    if (!auto_deref(sema, &expr->as.field.base))
        return false;
    base = expr->as.field.base;

    // p.x on a pointer to a struct points at that field, reading and writing still go through read and write
    bool through = type_kind(base->type) == TYPE_KIND_PTR && type_kind(type_info(base->type)->elem) == TYPE_KIND_STRUCT;
    Type owner = through ? type_info(base->type)->elem : base->type;
    if (type_kind(owner) != TYPE_KIND_STRUCT) {
        set_error(sema, name.line, name.column, "%s has no fields", type_name(base->type));
        return false;
    }

    const TypeInfo *info = type_info(owner);
    if (!find_field(info, name, &expr->as.field.index)) {
        set_error(sema, name.line, name.column, "no field '%.*s' in %s", (int)name.length, name.start, info->name);
        suggest_field(sema, info, name);
        return false;
    }
    if (through && info->is_packed) {
        set_error(sema, name.line, name.column, "fields of packed struct %s cannot be reached through a pointer",
                  info->name);
        set_help(sema, "read or write the whole struct, its fields may sit on any byte");
        return false;
    }
    if (through && base_checked) {
        set_error(sema, name.line, name.column, "a field behind a pointer only changes through write");
        set_help(sema, "write it like `p.%.*s.write(value);`", (int)name.length, name.start);
        return false;
    }

    expr->type = info->field_types[expr->as.field.index];
    if (through && (expr->type = type_ptr(expr->type)) == TYPE_UNKNOWN) {
        set_error(sema, expr->line, expr->column, "out of memory");
        return false;
    }
    return true;
}

static bool check_deref(Sema *sema, Scope *scope, AstExpr *expr, bool operand_checked) {
    AstExpr *operand = expr->as.deref.operand;
    if (!operand_checked && !check_expr(sema, scope, operand, TYPE_UNKNOWN))
        return false;

    if (!not_owned_temp(sema, operand))
        return false;

    if (type_kind(operand->type) != TYPE_KIND_BOX && type_kind(operand->type) != TYPE_KIND_REF) {
        set_error(sema, expr->line, expr->column, "cannot dereference %s", type_name(operand->type));
        return false;
    }

    expr->type = type_info(operand->type)->elem;
    return true;
}

// b.x on a box or reference to a struct means (*b).x, so a deref goes in between
static bool auto_deref(Sema *sema, AstExpr **base) {
    const TypeInfo *info = type_info((*base)->type);
    if (!info || (info->kind != TYPE_KIND_BOX && info->kind != TYPE_KIND_REF))
        return true;

    AstExpr *deref = calloc(1, sizeof(AstExpr));
    if (!deref) {
        set_error(sema, (*base)->line, (*base)->column, "out of memory");
        return false;
    }

    *deref = (AstExpr){.kind = AST_EXPR_DEREF, .type = info->elem, .line = (*base)->line, .column = (*base)->column};
    deref->as.deref.operand = *base;
    *base = deref;
    return true;
}

// expected is only a hint for integer literals, callers compare the result
static bool check_expr(Sema *sema, Scope *scope, AstExpr *expr, Type expected) {
    // module.f(), module.T.new() and module.E.A, the parts that are looked at before they are checked
    qualify(sema, expr);
    AstExpr *inner = expr->kind == AST_EXPR_CALL ? expr->as.call.callee : expr;
    qualify(sema, inner);
    if (inner->kind == AST_EXPR_FIELD)
        qualify(sema, inner->as.field.base);

    switch (expr->kind) {
        case AST_EXPR_INT:
            return check_int_literal(sema, expr, expected, false);

        case AST_EXPR_FLOAT:
            expr->type = expected == TYPE_F32 ? TYPE_F32 : TYPE_FLOAT;
            return true;

        case AST_EXPR_STRING:
            expr->type = TYPE_STR;
            return true;

        case AST_EXPR_CHAR:
            expr->type = TYPE_CHAR;
            return true;

        case AST_EXPR_BOOL:
            expr->type = TYPE_BOOL;
            return true;

        case AST_EXPR_IDENT: {
            Token name = expr->as.ident.name;
            Symbol *symbol = lookup_ident(sema, scope, expr);
            if (!symbol && expr->as.ident.has_module)
                return false;

            if (!symbol && is_word(name, "None")) {
                if (!is_generic(expected, TYPE_GENERIC_OPTION)) {
                    set_error(sema, name.line, name.column, "cannot infer the type of None, write the Option type out");
                    return false;
                }
                expr->as.ident.is_variant = true;
                expr->type = expected;
                return true;
            }

            if (!symbol) {
                set_error(sema, name.line, name.column, "undefined name '%.*s'", (int)name.length, name.start);
                suggest_name(sema, scope, name);
                return false;
            }

            if (symbol->type == TYPE_FUNC) {
                set_error(sema, name.line, name.column, "function '%.*s' is not a value", (int)name.length, name.start);
                return false;
            }

            if (symbol->is_type) {
                set_error(sema, name.line, name.column, "'%.*s' is a type, not a value", (int)name.length, name.start);
                return false;
            }

            if (symbol->moved) {
                set_error(sema, name.line, name.column, "use of moved value '%.*s'", (int)name.length, name.start);
                set_help(sema, "it was moved away before, give it a new value first or lend it with & where it moved");
                return false;
            }

            if (sema->defer_depth > 0)
                symbol->deferred = true;
            expr->type = symbol->type;
            return true;
        }

        case AST_EXPR_UNARY:
            return check_unary(sema, scope, expr, expected);

        case AST_EXPR_BINARY:
            return check_binary(sema, scope, expr, expected);

        case AST_EXPR_CALL:
            return check_call(sema, scope, expr, expected);

        case AST_EXPR_CAST:
            return check_cast(sema, scope, expr);

        case AST_EXPR_ARRAY:
            return check_array(sema, scope, expr, expected);

        case AST_EXPR_INDEX:
            return check_index(sema, scope, expr, false);

        case AST_EXPR_SLICE:
            return check_slice(sema, scope, expr);

        case AST_EXPR_STRUCT:
            return check_struct_literal(sema, scope, expr, expected);

        case AST_EXPR_FIELD:
            return check_field(sema, scope, expr, false, expected);

        case AST_EXPR_DEREF:
            return check_deref(sema, scope, expr, false);

        case AST_EXPR_SIZE_OF:
            expr->type = TYPE_UINT;
            return resolve_type(sema, scope, expr->as.size_of.type, &expr->as.size_of.resolved);

        case AST_EXPR_REF:
            return check_ref(sema, scope, expr);
    }

    return true;
}

// a variable holding an owned value can only be used after it was moved by assigning it again
// the variable named by ident is moved away, or the reason it cannot be
static bool move_variable(Sema *sema, Scope *scope, AstExpr *ident) {
    Symbol *symbol = lookup_ident(sema, scope, ident);
    Token name = ident->as.ident.name;
    if (symbol->is_global) {
        set_error(sema, name.line, name.column, "cannot move out of global '%.*s'", (int)name.length, name.start);
        set_help(sema, "a global lives as long as the program, lend it with &%.*s instead", (int)name.length, name.start);
        return false;
    }
    if (symbol->lent) {
        set_error(sema, name.line, name.column, "cannot move out of '%.*s', it belongs to the caller",
                  (int)name.length, name.start);
        set_help(sema, "mut self only lends the value, a method that takes self can move it");
        return false;
    }
    if (sema->defer_depth > 0) {
        set_error(sema, name.line, name.column, "cannot move '%.*s' inside a defer", (int)name.length, name.start);
        return false;
    }
    if (symbol->deferred) {
        set_error(sema, name.line, name.column, "cannot move '%.*s', a defer still uses it", (int)name.length,
                  name.start);
        return false;
    }
    symbol->moved = true;
    return true;
}

static bool take(Sema *sema, Scope *scope, AstExpr *value) {
    // a str parameter that goes anywhere is kept by the function
    if (value->kind == AST_EXPR_IDENT && value->type == TYPE_STR && !value->as.ident.is_variant) {
        Symbol *symbol = lookup_ident(sema, scope, value);
        if (symbol && symbol->kept)
            *symbol->kept = true;
    }
    if (!type_owned(value->type))
        return true;

    switch (value->kind) {
        case AST_EXPR_IDENT:
            if (value->as.ident.is_variant)
                return true;
            value->as.ident.is_move = true;
            return move_variable(sema, scope, value);

        // these make a fresh value that nobody else owns
        case AST_EXPR_CALL:
        case AST_EXPR_STRUCT:
        case AST_EXPR_ARRAY:
            return true;

        // a field of a variable takes the whole variable, the other fields are dropped right there
        case AST_EXPR_FIELD: {
            if (value->as.field.is_variant)
                return true;
            AstExpr *root = value;
            while (root->kind == AST_EXPR_FIELD && !root->as.field.is_variant &&
                   type_kind(root->as.field.base->type) == TYPE_KIND_STRUCT)
                root = root->as.field.base;
            if (root == value || root->kind != AST_EXPR_IDENT || root->as.ident.is_variant)
                break;
            value->as.field.is_move = true;
            return move_variable(sema, scope, root);
        }

        // x? already took x
        case AST_EXPR_UNARY:
            if (value->as.unary.op == TOKEN_QUESTION)
                return true;
            break;

        default:
            break;

    }

    // shortcut: moving out of a field, element or box would leave a hole behind, so it is not allowed yet
    set_error(sema, value->line, value->column, "cannot move %s out of here, it owns memory", type_name(value->type));
    set_help(sema, "only a whole variable can be moved, take this part out with remove or pop instead");
    return false;
}

// arrays and options can be built around a reference, structs never hold one
static bool holds_ref(Type type) {
    const TypeInfo *info = type_info(type);
    if (!info)
        return false;
    if (info->kind == TYPE_KIND_REF)
        return true;
    if (info->kind == TYPE_KIND_ARRAY || info->kind == TYPE_KIND_VEC || info->kind == TYPE_KIND_MAP ||
        (info->kind == TYPE_KIND_ENUM && info->generic))
        return holds_ref(info->elem) || holds_ref(info->error) || holds_ref(info->key);
    return false;
}

// a reference lives only as long as the call it is passed to, so it cannot be kept anywhere
static bool not_kept_ref(Sema *sema, const AstExpr *value) {
    if (!holds_ref(value->type))
        return true;
    set_error(sema, value->line, value->column, "references can only be passed to functions, cannot keep %s",
              type_name(value->type));
    set_help(sema, "a reference only lives for the call it is passed to, keep the value itself or where to find it");
    return false;
}

// the packed struct a place reaches into, its fields may sit on any byte so nothing may point at them
static const TypeInfo *packed_owner(const AstExpr *expr) {
    while (expr->kind == AST_EXPR_FIELD || expr->kind == AST_EXPR_INDEX) {
        const AstExpr *base = expr->kind == AST_EXPR_FIELD ? expr->as.field.base : expr->as.index.base;
        const TypeInfo *info = type_info(base->type);
        if (expr->kind == AST_EXPR_FIELD && info && info->kind == TYPE_KIND_STRUCT && info->is_packed)
            return info;
        expr = base;
    }
    return NULL;
}

static bool not_in_packed(Sema *sema, const AstExpr *place, const char *what) {
    const TypeInfo *packed = packed_owner(place);
    if (!packed)
        return true;
    set_error(sema, place->line, place->column, "cannot %s inside packed struct %s, its fields may sit on any byte",
              what, packed->name);
    set_help(sema, "copy the value out into a variable first");
    return false;
}

static bool check_ref(Sema *sema, Scope *scope, AstExpr *expr) {
    AstExpr *operand = expr->as.ref.operand;
    AstExprKind kind = operand->kind;
    if (kind != AST_EXPR_IDENT && kind != AST_EXPR_FIELD && kind != AST_EXPR_INDEX && kind != AST_EXPR_DEREF) {
        set_error(sema, operand->line, operand->column, "can only borrow a variable or a part of one");
        return false;
    }

    bool ok = expr->as.ref.is_mut ? check_inner_place(sema, scope, operand, PLACE_BORROW)
                                  : check_expr(sema, scope, operand, TYPE_UNKNOWN);
    if (!ok)
        return false;

    if (operand->type == TYPE_FUNC || type_kind(operand->type) == TYPE_KIND_REF) {
        set_error(sema, operand->line, operand->column, "cannot borrow %s", type_name(operand->type));
        return false;
    }
    if (!not_in_packed(sema, operand, "borrow"))
        return false;

    // the callee could replace a global's box, so nothing inside one can be borrowed
    AstExpr *root = place_root(operand);
    Symbol *global = root ? lookup_ident(sema, scope, root) : NULL;
    for (AstExpr *step = operand; global && global->is_global && step != root;) {
        if (step->kind == AST_EXPR_DEREF && type_kind(step->as.deref.operand->type) == TYPE_KIND_BOX) {
            set_error(sema, operand->line, operand->column, "cannot borrow inside the box of global '%.*s'",
                      (int)global->name.length, global->name.start);
            return false;
        }
        step = step->kind == AST_EXPR_FIELD ? step->as.field.base
               : step->kind == AST_EXPR_INDEX ? step->as.index.base
                                              : step->as.deref.operand;
    }

    expr->type = type_ref(operand->type, expr->as.ref.is_mut);
    if (expr->type == TYPE_UNKNOWN) {
        set_error(sema, expr->line, expr->column, "out of memory");
        return false;
    }
    return true;
}

// a value that goes somewhere, owned values are moved there
static bool check_value(Sema *sema, Scope *scope, AstExpr *value, Type expected) {
    if (!check_expr(sema, scope, value, expected))
        return false;

    if (value->type != expected && value->type != TYPE_UNKNOWN && expected != TYPE_UNKNOWN) {
        set_error(sema, value->line, value->column, "expected %s, found %s", type_name(expected), type_name(value->type));
        return false;
    }

    return take(sema, scope, value);
}

// the moved flags of every visible variable, so branches can be checked from the same start
typedef struct {
    Symbol **symbols;
    bool *moved;
    size_t count;
} Moves;

static bool save_moves(Sema *sema, Scope *scope, Moves *out) {
    size_t count = 0;
    for (Scope *s = scope; s; s = s->parent)
        count += s->count;

    out->symbols = malloc((count + 1) * sizeof(Symbol *));
    out->moved = malloc(count + 1);
    out->count = 0;
    if (!out->symbols || !out->moved) {
        free(out->symbols);
        free(out->moved);
        set_error(sema, 0, 0, "out of memory");
        return false;
    }

    for (Scope *s = scope; s; s = s->parent) {
        for (size_t i = 0; i < s->count; i++) {
            out->symbols[out->count] = &s->symbols[i];
            out->moved[out->count++] = s->symbols[i].moved;
        }
    }
    return true;
}

static void free_moves(Moves *moves) {
    free(moves->symbols);
    free(moves->moved);
}

// puts the saved flags back and keeps the ones there were in `kept`
static void swap_moves(Moves *moves, bool *kept) {
    for (size_t i = 0; i < moves->count; i++) {
        kept[i] = moves->symbols[i]->moved;
        moves->symbols[i]->moved = moves->moved[i];
    }
}

static bool is_builtin_panic(const Sema *sema, const AstExpr *expr) {
    if (sema->panic_overridden || expr->kind != AST_EXPR_CALL || expr->as.call.callee->kind != AST_EXPR_IDENT)
        return false;

    Token name = expr->as.call.callee->as.ident.name;
    return name.length == 5 && memcmp(name.start, "panic", 5) == 0;
}

static bool stmt_returns(const Sema *sema, const AstStmt *stmt) {
    if (!stmt)
        return false;

    switch (stmt->kind) {
        case AST_STMT_RETURN:
            return true;

        case AST_STMT_IF:
            return stmt->as.if_stmt.else_branch != NULL &&
                   stmt_returns(sema, stmt->as.if_stmt.then_branch) &&
                   stmt_returns(sema, stmt->as.if_stmt.else_branch);

        case AST_STMT_BLOCK:
            for (size_t i = 0; i < stmt->as.block.count; i++) {
                if (stmt_returns(sema, stmt->as.block.stmts[i]))
                    return true;
            }
            return false;

        // a panic never comes back, so it ends a path like a return
        case AST_STMT_EXPR:
            return is_builtin_panic(sema, stmt->as.expr.expr);

        // sema made sure some arm runs, so it returns when all of them do
        case AST_STMT_MATCH:
            for (size_t i = 0; i < stmt->as.match.count; i++) {
                if (!stmt_returns(sema, stmt->as.match.arms[i].body))
                    return false;
            }
            return true;

        case AST_STMT_IKWID:
            return stmt_returns(sema, stmt->as.ikwid.body);

        // shortcut: a loop never counts as returning, even `while true`
        case AST_STMT_WHILE:
        case AST_STMT_FOR:
        case AST_STMT_ASSIGN:
        case AST_STMT_BREAK:
        case AST_STMT_CONTINUE:
        case AST_STMT_DEFER:
        case AST_STMT_IMPORT:
        case AST_STMT_VAR_DECL:
        case AST_STMT_FUNC_DECL:
        case AST_STMT_STRUCT_DECL:
        case AST_STMT_ENUM_DECL:
        case AST_STMT_IMPL:
            return false;
    }

    return false;
}

static bool check_stmt(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return);
static bool is_template(const AstStmt *stmt);

static bool check_var_decl(Sema *sema, Scope *scope, AstStmt *stmt) {
    Token align = stmt->as.var_decl.align;
    uint64_t bytes;
    if (align.length > 0 && (!lexer_int_value(align, &bytes) || bytes == 0 || (bytes & (bytes - 1)) != 0 ||
                             bytes > ((uint64_t)1 << 30))) {
        set_error(sema, align.line, align.column, "align needs a power of two up to 1073741824");
        return false;
    }

    Token name = stmt->as.var_decl.name;
    AstExpr *value = stmt->as.var_decl.value;

    // plain `x = ...` on a visible name is an assignment
    if (!stmt->as.var_decl.is_mutable && !stmt->as.var_decl.has_type) {
        Symbol *existing = lookup(scope, name);

        // builtins cannot be assigned anyway, so `max = 0` makes a variable that hides one
        if (existing && existing->type == TYPE_FUNC && !existing->decl)
            existing = NULL;

        if (existing && existing->type == TYPE_FUNC) {
            set_error(sema, name.line, name.column, "cannot assign to function '%.*s'", (int)name.length, name.start);
            return false;
        }

        if (existing && existing->is_type) {
            set_error(sema, name.line, name.column, "cannot assign to type '%.*s'", (int)name.length, name.start);
            return false;
        }

        if (existing && !existing->is_mutable) {
            set_error(sema, name.line, name.column, "cannot assign to immutable '%.*s'", (int)name.length, name.start);
            immutable_help(sema, existing);
            return false;
        }

        if (existing) {
            stmt->as.var_decl.is_assignment = true;
            stmt->as.var_decl.resolved_type = existing->type;
            if (!check_value(sema, scope, value, existing->type))
                return false;
            existing->moved = false;
            return true;
        }
    }

    Type type = TYPE_UNKNOWN;

    if (stmt->as.var_decl.has_type && !resolve_type(sema, scope, stmt->as.var_decl.type, &type))
        return false;

    if (!check_value(sema, scope, value, type))
        return false;

    if (value->type == TYPE_VOID) {
        set_error(sema, value->line, value->column, "cannot assign void value");
        return false;
    }

    if (!not_kept_ref(sema, value))
        return false;

    if (!stmt->as.var_decl.has_type)
        type = value->type;

    stmt->as.var_decl.resolved_type = type;
    if (!scope_add(sema, scope, name, stmt->as.var_decl.is_mutable, type))
        return false;

    // the scope right under the builtins holds the globals
    Symbol *added = scope_find(scope, name);
    added->is_global = scope->parent && !scope->parent->parent;
    added->is_pub = added->is_global && stmt->as.var_decl.is_pub;
    return true;
}

// a place is a mutable variable or an element or field inside one
static bool check_place(Sema *sema, Scope *scope, AstExpr *target, PlaceUse use);

// assigning a whole moved variable gives it a value again, but a part of it needs the rest to be there
static bool check_inner_place(Sema *sema, Scope *scope, AstExpr *base, PlaceUse use) {
    // a reference is changed through, not reassigned, so it only has to be &mut
    Symbol *ref = base->kind == AST_EXPR_IDENT ? lookup_ident(sema, scope, base) : NULL;
    if (ref && type_kind(ref->type) == TYPE_KIND_REF) {
        base->type = ref->type;
        if (type_info(ref->type)->mutable)
            return true;
        Token name = base->as.ident.name;
        set_error(sema, name.line, name.column, "cannot change anything through '%.*s', it is not a &mut reference",
                  (int)name.length, name.start);
        return false;
    }

    if (!check_place(sema, scope, base, use))
        return false;

    Symbol *symbol = base->kind == AST_EXPR_IDENT ? lookup_ident(sema, scope, base) : NULL;
    if (symbol && symbol->moved) {
        Token name = base->as.ident.name;
        set_error(sema, name.line, name.column, "use of moved value '%.*s'", (int)name.length, name.start);
        set_help(sema, "it was moved away before, give it a new value first or lend it with & where it moved");
        return false;
    }
    return true;
}

// use only changes the messages
static bool check_place(Sema *sema, Scope *scope, AstExpr *target, PlaceUse use) {
    if (target->kind == AST_EXPR_DEREF)
        return check_inner_place(sema, scope, target->as.deref.operand, use) && check_deref(sema, scope, target, true);

    if (target->kind == AST_EXPR_FIELD)
        return check_inner_place(sema, scope, target->as.field.base, use) && check_field(sema, scope, target, true, TYPE_UNKNOWN);

    if (target->kind == AST_EXPR_INDEX) {
        AstExpr *base = target->as.index.base;
        if (!check_inner_place(sema, scope, base, use) || !check_index(sema, scope, target, true))
            return false;

        if (type_kind(base->type) == TYPE_KIND_SLICE) {
            set_error(sema, target->line, target->column, "cannot assign through a slice, slices are read only");
            return false;
        }
        return true;
    }

    if (target->kind != AST_EXPR_IDENT) {
        set_error(sema, target->line, target->column,
                  use == PLACE_METHOD ? "a mut method needs a variable it can change"
                  : use == PLACE_BORROW ? "can only borrow a variable or a part of one"
                                        : "invalid assignment target");
        return false;
    }

    Token name = target->as.ident.name;
    Symbol *symbol = lookup(scope, name);

    if (!symbol) {
        set_error(sema, name.line, name.column, "undefined name '%.*s'", (int)name.length, name.start);
        suggest_name(sema, scope, name);
        return false;
    }

    if (symbol->type == TYPE_FUNC) {
        set_error(sema, name.line, name.column, "cannot assign to function '%.*s'", (int)name.length, name.start);
        return false;
    }

    if (symbol->is_type) {
        set_error(sema, name.line, name.column, "cannot assign to type '%.*s'", (int)name.length, name.start);
        return false;
    }

    if (!symbol->is_mutable) {
        set_error(sema, name.line, name.column,
                  use == PLACE_METHOD ? "cannot call a mut method on immutable '%.*s'"
                  : use == PLACE_BORROW ? "cannot borrow immutable '%.*s' as mutable"
                                        : "cannot assign to immutable '%.*s'",
                  (int)name.length, name.start);
        immutable_help(sema, symbol);
        return false;
    }

    target->type = symbol->type;
    return true;
}

// the value is checked before the target, which is also the order they run in
static bool check_assign(Sema *sema, Scope *scope, AstStmt *stmt) {
    AstExpr *target = stmt->as.assign.target;

    if (!check_place(sema, scope, target, PLACE_ASSIGN))
        return false;

    bool allowed = is_bit_op(stmt->as.assign.op) ? type_is_integer(target->type) : is_numeric(target->type);
    if (stmt->as.assign.op != TOKEN_EQUAL && !allowed) {
        set_error(sema, stmt->line, stmt->column, "operator not supported for %s", type_name(target->type));
        return false;
    }

    if (!check_value(sema, scope, stmt->as.assign.value, target->type))
        return false;

    if (target->kind == AST_EXPR_IDENT)
        lookup_ident(sema, scope, target)->moved = false;
    return true;
}

static bool check_func_body(Sema *sema, Scope *scope, AstStmt *stmt, Symbol *func_sym) {
    Type return_type = func_sym->return_type;
    Scope params = {.parent = scope};
    bool ok = true;

    // &self is a reference like a & parameter, so reading it never moves the caller's value
    Type self_type = stmt->as.func_decl.self_ref ? type_ref(func_sym->owner, false) : func_sym->owner;
    if (stmt->as.func_decl.self_ref && self_type == TYPE_UNKNOWN) {
        set_error(sema, stmt->line, stmt->column, "out of memory");
        return false;
    }
    if (stmt->as.func_decl.has_self)
        ok = scope_add(sema, &params, stmt->as.func_decl.self_name, stmt->as.func_decl.self_mutable, self_type);
    if (ok && stmt->as.func_decl.has_self)
        params.symbols[0].lent = stmt->as.func_decl.self_mutable;

    for (size_t i = 0; ok && i < stmt->as.func_decl.param_count; i++) {
        AstParam *param = &stmt->as.func_decl.params[i];
        ok = scope_add(sema, &params, param->name, false, func_sym->param_types[i]);
        if (ok)
            params.symbols[params.count - 1].is_param = true;
        if (ok && func_sym->param_types[i] == TYPE_STR)
            params.symbols[params.count - 1].kept = &param->kept;
    }

    Type outer_return = sema->return_type;
    uint32_t outer_ikwid = sema->ikwid_depth;
    sema->return_type = return_type;
    sema->ikwid_depth = stmt->as.func_decl.is_ikwid;
    if (ok)
        ok = check_stmt(sema, &params, stmt->as.func_decl.body, return_type);
    sema->return_type = outer_return;
    sema->ikwid_depth = outer_ikwid;

    if (ok && return_type != TYPE_VOID && !stmt_returns(sema, stmt->as.func_decl.body)) {
        Token name = stmt->as.func_decl.name;
        set_error(sema, name.line, name.column, "missing return in function '%.*s'", (int)name.length, name.start);
        set_help(sema, "every path has to end in a return, a loop never counts as one");
        ok = false;
    }

    scope_free(&params);
    return ok;
}

static bool check_return(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return) {
    if (current_return == TYPE_UNKNOWN) {
        set_error(sema, stmt->line, stmt->column, "return outside function");
        return false;
    }

    if (sema->defer_depth > 0) {
        set_error(sema, stmt->line, stmt->column, "cannot return from inside a defer");
        return false;
    }

    AstExpr *value = stmt->as.ret.value;

    if (current_return == TYPE_VOID) {
        if (value) {
            if (!check_expr(sema, scope, value, TYPE_UNKNOWN))
                return false;
            set_error(sema, value->line, value->column, "cannot return value from void function");
            return false;
        }
        return true;
    }

    if (!value) {
        set_error(sema, stmt->line, stmt->column, "expected return value");
        return false;
    }

    return check_value(sema, scope, value, current_return);
}

// checks one branch from the saved start, then ors what it moved into moved.
// a branch that returns ends there, so what it moved does not matter afterwards
static bool check_branch(Sema *sema, Scope *scope, AstStmt *branch, Type current_return, Moves *start, bool *moved,
                         bool *kept) {
    swap_moves(start, kept);
    if (!check_stmt(sema, scope, branch, current_return))
        return false;

    bool returns = stmt_returns(sema, branch);
    for (size_t i = 0; i < start->count; i++)
        moved[i] = moved[i] || (!returns && start->symbols[i]->moved);
    return true;
}

static void finish_branches(Moves *start, const bool *moved) {
    for (size_t i = 0; i < start->count; i++)
        start->symbols[i]->moved = moved[i];
}

static bool check_if_stmt(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return) {
    if (!check_value(sema, scope, stmt->as.if_stmt.condition, TYPE_BOOL))
        return false;

    Moves start;
    if (!save_moves(sema, scope, &start))
        return false;

    bool *moved = calloc(start.count + 1, sizeof(bool));
    bool *kept = calloc(start.count + 1, sizeof(bool));
    bool ok = moved && kept;
    if (!ok)
        set_error(sema, stmt->line, stmt->column, "out of memory");

    // no else is an empty branch that moves nothing
    AstStmt *else_branch = stmt->as.if_stmt.else_branch;
    ok = ok && check_branch(sema, scope, stmt->as.if_stmt.then_branch, current_return, &start, moved, kept);
    if (ok && else_branch) {
        ok = check_branch(sema, scope, else_branch, current_return, &start, moved, kept);
    } else if (ok) {
        for (size_t i = 0; i < start.count; i++)
            moved[i] = moved[i] || start.moved[i];
    }

    if (ok)
        finish_branches(&start, moved);
    free(moved);
    free(kept);
    free_moves(&start);
    return ok;
}

// a value moved in a loop would be gone on the next round
static bool check_loop_body(Sema *sema, Scope *scope, AstStmt *body, Type current_return) {
    Moves start;
    if (!save_moves(sema, scope, &start))
        return false;

    sema->loop_depth++;
    bool ok = check_stmt(sema, scope, body, current_return);
    sema->loop_depth--;

    for (size_t i = 0; ok && i < start.count; i++) {
        Symbol *symbol = start.symbols[i];
        if (symbol->moved && !start.moved[i]) {
            set_error(sema, body->line, body->column, "'%.*s' is moved inside a loop", (int)symbol->name.length,
                      symbol->name.start);
            set_help(sema, "the next round would find it gone, move it after the loop or give it a new value in the loop");
            ok = false;
        }
    }

    free_moves(&start);
    return ok;
}

static bool check_while_stmt(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return) {
    if (!check_value(sema, scope, stmt->as.while_stmt.condition, TYPE_BOOL))
        return false;

    return check_loop_body(sema, scope, stmt->as.while_stmt.body, current_return);
}

// the pieces check_for_each builds, all placed where the loop's items are written
static AstExpr *made_expr(AstExprKind kind, uint32_t line, uint32_t column) {
    AstExpr *expr = calloc(1, sizeof(AstExpr));
    if (expr) {
        expr->kind = kind;
        expr->line = line;
        expr->column = column;
    }
    return expr;
}

static Token made_token(TokenType type, const char *text, uint32_t line, uint32_t column) {
    return (Token){type, text, strlen(text), line, column};
}

static AstExpr *made_ident(const char *text, uint32_t line, uint32_t column) {
    AstExpr *expr = made_expr(AST_EXPR_IDENT, line, column);
    if (expr)
        expr->as.ident.name = made_token(TOKEN_IDENTIFIER, text, line, column);
    return expr;
}

// callee(arg) or callee(), it owns what it is given, also when it fails
static AstExpr *made_call(AstExpr *callee, AstExpr *arg, uint32_t line, uint32_t column) {
    AstExpr *expr = callee ? made_expr(AST_EXPR_CALL, line, column) : NULL;
    AstExpr **args = arg ? malloc(sizeof(AstExpr *)) : NULL;
    if (!expr || (arg && !args)) {
        free(expr);
        free(args);
        ast_expr_free(callee);
        ast_expr_free(arg);
        return NULL;
    }
    if (arg)
        args[0] = arg;
    expr->as.call.callee = callee;
    expr->as.call.args = args;
    expr->as.call.arg_count = arg != NULL;
    return expr;
}

// base[index], it owns both
static AstExpr *made_index(AstExpr *base, AstExpr *index, uint32_t line, uint32_t column) {
    AstExpr *expr = base && index ? made_expr(AST_EXPR_INDEX, line, column) : NULL;
    if (!expr) {
        ast_expr_free(base);
        ast_expr_free(index);
        return NULL;
    }
    expr->as.index.base = base;
    expr->as.index.index = index;
    return expr;
}

static AstStmt *made_stmt(AstStmtKind kind, const AstStmt *at) {
    AstStmt *stmt = calloc(1, sizeof(AstStmt));
    if (stmt) {
        stmt->kind = kind;
        stmt->line = at->line;
        stmt->column = at->column;
        stmt->module = at->module;
    }
    return stmt;
}

// name = value, it owns value
static AstStmt *made_decl(Token name, AstExpr *value, const AstStmt *at) {
    AstStmt *stmt = value ? made_stmt(AST_STMT_VAR_DECL, at) : NULL;
    if (!stmt) {
        ast_expr_free(value);
        return NULL;
    }
    stmt->as.var_decl.name = name;
    stmt->as.var_decl.value = value;
    return stmt;
}

// only a place can be read twice without making a second value
static bool is_place_expr(const AstExpr *expr) {
    if (expr->kind == AST_EXPR_FIELD)
        return is_place_expr(expr->as.field.base);
    if (expr->kind == AST_EXPR_INDEX)
        return is_place_expr(expr->as.index.base);
    return expr->kind == AST_EXPR_IDENT;
}

// name = value as the next part, checked right away. out is the name to use after it
static bool name_value(Sema *sema, Scope *block, const AstStmt *at, const char *name, AstExpr *value, AstStmt **parts,
                       size_t *count, AstExpr **out, Type current_return) {
    uint32_t line = value ? value->line : at->line;
    uint32_t column = value ? value->column : at->column;
    AstStmt *decl = made_decl(made_token(TOKEN_IDENTIFIER, name, line, column), value, at);
    *out = decl ? made_ident(name, line, column) : NULL;
    if (decl)
        parts[(*count)++] = decl;
    if (!*out) {
        set_error(sema, line, column, "out of memory");
        return false;
    }
    return check_stmt(sema, block, decl, current_return);
}

// for for.index in 0..len(items) { var = items[for.index]; body }, it owns items and body
static AstStmt *made_loop(Token var, AstExpr *items, AstStmt *body, const AstStmt *at) {
    uint32_t line = items->line;
    uint32_t column = items->column;
    AstExpr *again = ast_expr_clone(items);
    AstExpr *zero = made_expr(AST_EXPR_INT, line, column);
    AstExpr *end = made_call(made_ident(builtin_len, line, column), items, line, column);
    AstExpr *item = made_index(again, made_ident("for.index", line, column), line, column);
    AstStmt *decl = made_decl(var, item, at);
    AstStmt **inner = malloc(2 * sizeof(AstStmt *));
    AstStmt *wrap = made_stmt(AST_STMT_BLOCK, at);
    AstStmt *loop = made_stmt(AST_STMT_FOR, at);
    if (!zero || !end || !decl || !inner || !wrap || !loop) {
        ast_expr_free(zero);
        ast_expr_free(end);
        ast_stmt_free(decl);
        ast_stmt_free(body);
        free(inner);
        free(wrap);
        free(loop);
        return NULL;
    }

    zero->as.literal.token = made_token(TOKEN_INTEGER, "0", line, column);
    inner[0] = decl;
    inner[1] = body;
    wrap->as.block.stmts = inner;
    wrap->as.block.count = 2;
    loop->as.for_stmt.var = made_token(TOKEN_IDENTIFIER, "for.index", line, column);
    loop->as.for_stmt.start = zero;
    loop->as.for_stmt.end = end;
    loop->as.for_stmt.body = wrap;
    return loop;
}

// for x in items { body } becomes a block
//     { for.items = items; for for.index in 0..len(for.items) { x = for.items[for.index]; body } }
// a place is used as it is so nothing moves out of it, and text goes over its chars.
// each part is checked as soon as it is made, so items is checked exactly once
static bool check_for_each(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return) {
    AstExpr *items = stmt->as.for_stmt.start;
    AstStmt *body = stmt->as.for_stmt.body;
    Token var = stmt->as.for_stmt.var;
    uint32_t line = items->line;
    uint32_t column = items->column;

    // the named items, the chars of text, then the loop
    AstStmt **parts = calloc(3, sizeof(AstStmt *));
    size_t count = 0;
    Scope block = {.parent = scope};
    bool ok = parts != NULL;
    if (!ok)
        set_error(sema, line, column, "out of memory");

    // a fresh value is kept in a variable first, after that it is a place like any other
    if (ok && !is_place_expr(items)) {
        AstExpr *value = items;
        items = NULL;
        ok = name_value(sema, &block, stmt, "for.items", value, parts, &count, &items, current_return);
    }
    ok = ok && check_expr(sema, &block, items, TYPE_UNKNOWN) && not_in_packed(sema, items, "loop over an array");

    Type type = ok ? items->type : TYPE_UNKNOWN;
    if (type_kind(type) == TYPE_KIND_REF)
        type = type_info(type)->elem;
    if (ok && (type == TYPE_STR || type == TYPE_STRING)) {
        AstExpr *method = made_expr(AST_EXPR_FIELD, line, column);
        if (method) {
            method->as.field.base = items;
            method->as.field.name = made_token(TOKEN_IDENTIFIER, "chars", line, column);
        } else {
            ast_expr_free(items);
        }
        items = NULL;
        ok = name_value(sema, &block, stmt, "for.chars", made_call(method, NULL, line, column), parts, &count, &items,
                        current_return);
        type = type_vec(TYPE_CHAR);
    } else if (ok && !is_sequence(type) && type_kind(type) != TYPE_KIND_VEC) {
        set_error(sema, line, column, "cannot loop over %s, only over arrays, slices, Vec and strings", type_name(type));
        ok = false;
    }

    AstStmt *loop = NULL;
    if (ok) {
        loop = made_loop(var, items, body, stmt);
        items = NULL;
        body = NULL;
        if (loop)
            parts[count++] = loop;
        else
            set_error(sema, line, column, "out of memory");
        ok = loop && check_stmt(sema, &block, loop, current_return);
    }

    // either way the for is a block of the parts now, and it is freed like one
    ast_expr_free(items);
    ast_stmt_free(body);
    stmt->kind = AST_STMT_BLOCK;
    stmt->as.block.stmts = parts;
    stmt->as.block.count = count;
    scope_free(&block);
    return ok;
}


static bool check_for_stmt(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return) {
    if (!stmt->as.for_stmt.end)
        return check_for_each(sema, scope, stmt, current_return);

    AstExpr *first = stmt->as.for_stmt.start;
    AstExpr *second = stmt->as.for_stmt.end;

    // like binary ops, the non literal bound decides the type so `0..u` works for a uint u
    if (is_int_literal(first) && !is_int_literal(second)) {
        first = stmt->as.for_stmt.end;
        second = stmt->as.for_stmt.start;
    }

    if (!check_expr(sema, scope, first, TYPE_UNKNOWN))
        return false;

    Type type = first->type;
    if (type != TYPE_INT && type != TYPE_UINT) {
        set_error(sema, first->line, first->column, "for range needs int or uint, found %s", type_name(type));
        return false;
    }

    if (!check_value(sema, scope, second, type))
        return false;

    Scope loop_scope = {.parent = scope};
    bool ok = scope_add(sema, &loop_scope, stmt->as.for_stmt.var, false, type);
    if (ok)
        loop_scope.symbols[0].is_param = true;

    ok = ok && check_loop_body(sema, &loop_scope, stmt->as.for_stmt.body, current_return);

    scope_free(&loop_scope);
    return ok;
}

// one arm, its bindings live in a scope of their own around the body
static bool check_arm(Sema *sema, Scope *scope, AstMatchArm *arm, Type type, bool by_ref, bool *covered,
                      Type current_return) {
    const TypeInfo *info = type_info(type);
    Scope arm_scope = {.parent = scope};
    bool ok = true;

    if (!arm->is_wildcard) {
        Symbol *symbol = !arm->has_enum_name ? NULL
                         : arm->has_module   ? lookup_in(sema, arm->module, arm->enum_name)
                                             : lookup(scope, arm->enum_name);
        Token name = arm->enum_name;
        if (arm->has_module && !symbol)
            return false;
        if (arm->has_enum_name && (!symbol || !symbol->is_type || !symbol_names(symbol, type))) {
            set_error(sema, name.line, name.column, "expected a %s pattern, found '%.*s'",
                      type_name(type), (int)name.length, name.start);
            return false;
        }

        if (!check_variant_name(sema, type, arm->variant, &arm->variant_index))
            return false;

        Token variant = arm->variant;
        uint32_t size = info->variant_sizes[arm->variant_index];
        if (covered[arm->variant_index]) {
            set_error(sema, variant.line, variant.column, "variant '%.*s' is already matched", (int)variant.length, variant.start);
            return false;
        }
        if (arm->binding_count != size) {
            set_error(sema, variant.line, variant.column, "variant '%.*s' has %u values, the pattern binds %zu",
                      (int)variant.length, variant.start, size, arm->binding_count);
            return false;
        }
        covered[arm->variant_index] = true;

        for (size_t b = 0; ok && b < arm->binding_count; b++) {
            Token binding = arm->bindings[b];
            if (binding.length == 1 && binding.start[0] == '_')
                continue;
            Type field = info->field_types[info->variant_starts[arm->variant_index] + b];
            Type bound = by_ref ? lent_type(field) : field;
            if (bound == TYPE_UNKNOWN) {
                set_error(sema, binding.line, binding.column, "out of memory");
                ok = false;
                break;
            }
            ok = scope_add(sema, &arm_scope, binding, false, bound);
            if (ok)
                arm_scope.symbols[arm_scope.count - 1].is_param = true;
        }
    }

    ok = ok && check_stmt(sema, &arm_scope, arm->body, current_return);
    scope_free(&arm_scope);
    return ok;
}

// every variant needs an arm unless a `_` arm takes the rest
static bool check_match(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return) {
    AstExpr *value = stmt->as.match.value;
    if (!check_expr(sema, scope, value, TYPE_UNKNOWN))
        return false;

    // through a & the arms only look, so nothing moves and owned parts are lent.
    // shortcut: a &mut is refused, an arm could change the value its bindings look into
    const TypeInfo *ref = type_kind(value->type) == TYPE_KIND_REF ? type_info(value->type) : NULL;
    bool by_ref = ref && !ref->mutable && type_kind(ref->elem) == TYPE_KIND_ENUM;
    Type type = by_ref ? ref->elem : value->type;
    stmt->as.match.by_ref = by_ref;
    if (type_kind(type) != TYPE_KIND_ENUM) {
        set_error(sema, value->line, value->column, ref && ref->mutable ? "cannot match through %s yet, use a & reference"
                                                                        : "cannot match on %s",
                  type_name(value->type));
        return false;
    }

    // the arms take the values out, so an owned enum is moved into the match
    if (!by_ref && (!take(sema, scope, value) || !not_kept_ref(sema, value)))
        return false;

    Moves start;
    if (!save_moves(sema, scope, &start))
        return false;
    bool *moved = calloc(start.count + 1, sizeof(bool));
    bool *kept = calloc(start.count + 1, sizeof(bool));

    const TypeInfo *info = type_info(type);
    bool *covered = calloc(info->variant_count + 1, sizeof(bool));
    if (!covered || !moved || !kept) {
        set_error(sema, stmt->line, stmt->column, "out of memory");
        free(covered);
        free(moved);
        free(kept);
        free_moves(&start);
        return false;
    }

    bool ok = true;
    bool has_wildcard = false;
    for (size_t i = 0; ok && i < stmt->as.match.count; i++) {
        AstMatchArm *arm = &stmt->as.match.arms[i];
        if (has_wildcard) {
            set_error(sema, arm->body->line, arm->body->column, "unreachable arm after '_'");
            ok = false;
            break;
        }

        has_wildcard = arm->is_wildcard;
        swap_moves(&start, kept);
        ok = check_arm(sema, scope, arm, type, by_ref, covered, current_return);

        bool returns = ok && stmt_returns(sema, arm->body);
        for (size_t s = 0; ok && s < start.count; s++)
            moved[s] = moved[s] || (!returns && start.symbols[s]->moved);
    }

    if (ok)
        finish_branches(&start, moved);
    free(moved);
    free(kept);
    free_moves(&start);

    for (size_t v = 0; ok && !has_wildcard && v < info->variant_count; v++) {
        if (!covered[v]) {
            Token name = info->variant_names[v];
            set_error(sema, stmt->line, stmt->column, "match is missing variant '%.*s'", (int)name.length, name.start);
            set_help(sema, "add an arm for %.*s, or a _ arm for the rest", (int)name.length, name.start);
            ok = false;
        }
    }

    free(covered);
    return ok;
}

// the body is checked where it is written, it only runs later
static bool check_defer(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return) {
    if (current_return == TYPE_UNKNOWN) {
        set_error(sema, stmt->line, stmt->column, "defer outside function");
        return false;
    }

    uint32_t loops = sema->loop_depth;
    sema->loop_depth = 0;
    sema->defer_depth++;
    bool ok = check_stmt(sema, scope, stmt->as.defer.body, current_return);
    sema->defer_depth--;
    sema->loop_depth = loops;
    return ok;
}

static bool check_jump(Sema *sema, AstStmt *stmt) {
    if (sema->loop_depth > 0)
        return true;

    if (sema->defer_depth > 0) {
        set_error(sema, stmt->line, stmt->column, "cannot %s out of a defer", stmt->kind == AST_STMT_BREAK ? "break" : "continue");
        return false;
    }

    set_error(sema, stmt->line, stmt->column, "%s outside loop", stmt->kind == AST_STMT_BREAK ? "break" : "continue");
    return false;
}

static bool check_block(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return) {
    Scope block = {.parent = scope};
    bool ok = true;

    for (size_t i = 0; ok && i < stmt->as.block.count; i++) {
        AstStmt *inner = stmt->as.block.stmts[i];

        if (inner->kind == AST_STMT_FUNC_DECL) {
            Token name = inner->as.func_decl.name;
            set_error(sema, name.line, name.column, "functions can only be declared at top level");
            ok = false;
        } else if (inner->kind == AST_STMT_STRUCT_DECL) {
            Token name = inner->as.struct_decl.name;
            set_error(sema, name.line, name.column, "structs can only be declared at top level");
            ok = false;
        } else if (inner->kind == AST_STMT_ENUM_DECL) {
            Token name = inner->as.enum_decl.name;
            set_error(sema, name.line, name.column, "enums can only be declared at top level");
            ok = false;
        } else if (inner->kind == AST_STMT_IMPL) {
            set_error(sema, inner->line, inner->column, "impl blocks can only be at top level");
            ok = false;
        } else {
            ok = check_stmt(sema, &block, inner, current_return);
        }
    }

    scope_free(&block);
    return ok;
}

static bool check_stmt(Sema *sema, Scope *scope, AstStmt *stmt, Type current_return) {
    switch (stmt->kind) {
        case AST_STMT_VAR_DECL:
            return check_var_decl(sema, scope, stmt);

        case AST_STMT_IMPORT:
            return true;

        case AST_STMT_FUNC_DECL:
            if (is_template(stmt) || (stmt->as.func_decl.is_extern && !stmt->as.func_decl.body))
                return true;
            return check_func_body(sema, scope, stmt, lookup(scope, stmt->as.func_decl.name));

        case AST_STMT_IMPL:
            if (is_template(stmt))
                return true;
            for (size_t i = 0; i < stmt->as.impl.count; i++) {
                AstStmt *method = stmt->as.impl.methods[i];
                Symbol *symbol = find_method(scope, method->as.func_decl.owner, method->as.func_decl.name);
                if (!check_func_body(sema, scope, method, symbol))
                    return false;
            }
            return true;

        // declare_structs already did all the work
        case AST_STMT_STRUCT_DECL:
        case AST_STMT_ENUM_DECL:
            return true;

        case AST_STMT_MATCH:
            return check_match(sema, scope, stmt, current_return);

        case AST_STMT_IF:
            return check_if_stmt(sema, scope, stmt, current_return);

        case AST_STMT_WHILE:
            return check_while_stmt(sema, scope, stmt, current_return);

        case AST_STMT_FOR:
            return check_for_stmt(sema, scope, stmt, current_return);

        case AST_STMT_BREAK:
        case AST_STMT_CONTINUE:
            return check_jump(sema, stmt);

        case AST_STMT_ASSIGN:
            return check_assign(sema, scope, stmt);

        case AST_STMT_RETURN:
            return check_return(sema, scope, stmt, current_return);

        case AST_STMT_DEFER:
            return check_defer(sema, scope, stmt, current_return);

        case AST_STMT_IKWID: {
            sema->ikwid_depth++;
            bool ok = check_stmt(sema, scope, stmt->as.ikwid.body, current_return);
            sema->ikwid_depth--;
            return ok;
        }

        case AST_STMT_EXPR:
            return check_expr(sema, scope, stmt->as.expr.expr, TYPE_UNKNOWN);

        case AST_STMT_BLOCK:
            return check_block(sema, scope, stmt, current_return);
    }

    return true;
}

static bool add_builtin(Sema *sema, Scope *scope, const char *name, bool is_variadic,
                        const Type *params, size_t param_count, Type return_type) {
    Symbol symbol = {
        .name = {TOKEN_IDENTIFIER, name, strlen(name), 0, 0},
        .is_variadic = is_variadic,
        .type = TYPE_FUNC,
        .return_type = return_type,
        .param_count = param_count
    };

    if (param_count > 0) {
        symbol.param_types = malloc(param_count * sizeof(Type));
        if (!symbol.param_types) {
            set_error(sema, 0, 0, "out of memory");
            return false;
        }
        memcpy(symbol.param_types, params, param_count * sizeof(Type));
    }

    Symbol *added = scope_add_symbol(sema, scope, symbol);
    if (!added) {
        free(symbol.param_types);
        return false;
    }

    added->is_len = strcmp(name, "len") == 0;
    added->is_box = strcmp(name, "box") == 0;
    added->is_math = strcmp(name, "abs") == 0 || strcmp(name, "min") == 0 || strcmp(name, "max") == 0 ||
                     strncmp(name, "wrapping_", 9) == 0;
    added->is_to_string = strcmp(name, "to_string") == 0;
    return true;
}

// true when a value of type is or holds a target, a struct that holds itself would be infinitely big.
// slices only point at their items, so they end the search. depth stops cycles that miss target
static bool holds(Type type, Type target, size_t depth) {
    const TypeInfo *info = type_info(type);
    if (type == target)
        return true;
    if (!info || depth == 0)
        return false;

    if (info->kind == TYPE_KIND_ARRAY)
        return holds(info->elem, target, depth);

    bool has_fields = info->kind == TYPE_KIND_STRUCT || info->kind == TYPE_KIND_ENUM;
    for (size_t i = 0; has_fields && i < info->field_count; i++) {
        if (holds(info->field_types[i], target, depth - 1))
            return true;
    }
    return false;
}

static bool holds_itself(Type type, size_t depth) {
    const TypeInfo *info = type_info(type);
    for (size_t i = 0; i < info->field_count; i++) {
        if (holds(info->field_types[i], type, depth))
            return true;
    }
    return false;
}

// what a packed struct can hold: nothing in it may need its own alignment or point back at it
static bool packable(Type type) {
    const TypeInfo *info = type_info(type);
    if (info && info->kind == TYPE_KIND_ARRAY)
        return packable(info->elem);
    if (info)
        return info->kind == TYPE_KIND_PTR || (info->kind == TYPE_KIND_STRUCT && info->is_packed);
    return is_numeric(type) || type == TYPE_BOOL || type == TYPE_CHAR;
}

static bool declare_struct_fields(Sema *sema, Scope *globals, const AstStmt *stmt, Type type) {
    size_t count = stmt->as.struct_decl.count;
    Token *names = malloc((count + 1) * sizeof(Token));
    Type *types = malloc((count + 1) * sizeof(Type));
    bool ok = names && types;
    if (!ok)
        set_error(sema, stmt->line, stmt->column, "out of memory");

    for (size_t i = 0; ok && i < count; i++) {
        names[i] = stmt->as.struct_decl.fields[i].name;
        ok = resolve_type(sema, globals, stmt->as.struct_decl.fields[i].type, &types[i]);
        if (ok && stmt->as.struct_decl.is_packed && !packable(types[i])) {
            set_error(sema, names[i].line, names[i].column,
                      "a packed struct holds numbers, bool, char, pointers, arrays of them and packed structs, not %s",
                      type_name(types[i]));
            ok = false;
        }

        for (size_t j = 0; ok && j < i; j++) {
            if (same_name(names[j], names[i])) {
                set_error(sema, names[i].line, names[i].column, "field '%.*s' is already declared",
                          (int)names[i].length, names[i].start);
                ok = false;
            }
        }
    }

    if (ok && !type_set_fields(type, names, types, count)) {
        set_error(sema, stmt->line, stmt->column, "out of memory");
        ok = false;
    }

    free(names);
    free(types);
    return ok;
}

static bool declare_enum_variants(Sema *sema, Scope *globals, const AstStmt *stmt, Type type) {
    size_t count = stmt->as.enum_decl.count;
    size_t total = 0;
    for (size_t i = 0; i < count; i++)
        total += stmt->as.enum_decl.variants[i].count;

    Token *names = malloc((count + 1) * sizeof(Token));
    uint32_t *sizes = malloc((count + 1) * sizeof(uint32_t));
    Type *types = malloc((total + 1) * sizeof(Type));
    bool ok = names && sizes && types;
    if (!ok)
        set_error(sema, stmt->line, stmt->column, "out of memory");

    size_t next = 0;
    for (size_t i = 0; ok && i < count; i++) {
        const AstVariant *variant = &stmt->as.enum_decl.variants[i];
        names[i] = variant->name;
        sizes[i] = (uint32_t)variant->count;

        for (size_t t = 0; ok && t < variant->count; t++)
            ok = resolve_type(sema, globals, variant->types[t], &types[next++]);

        for (size_t j = 0; ok && j < i; j++) {
            if (same_name(names[j], names[i])) {
                set_error(sema, names[i].line, names[i].column, "variant '%.*s' is already declared",
                          (int)names[i].length, names[i].start);
                ok = false;
            }
        }
    }

    if (ok && !type_set_variants(type, names, sizes, count, types)) {
        set_error(sema, stmt->line, stmt->column, "out of memory");
        ok = false;
    }

    free(names);
    free(sizes);
    free(types);
    return ok;
}

static bool is_type_decl(const AstStmt *stmt) {
    return stmt->kind == AST_STMT_STRUCT_DECL || stmt->kind == AST_STMT_ENUM_DECL;
}

static bool distinct_type_params(Sema *sema, const Token *params, size_t count) {
    for (size_t i = 0; i < count; i++) {
        for (size_t j = 0; j < i; j++) {
            if (same_name(params[i], params[j])) {
                set_error(sema, params[i].line, params[i].column, "type parameter '%.*s' is already declared",
                          (int)params[i].length, params[i].start);
                return false;
            }
        }
    }
    return true;
}

// generic declarations are only templates, their copies are what gets checked
static bool is_template(const AstStmt *stmt) {
    size_t count;
    type_params_of(stmt, &count);
    return count > 0 || (stmt->kind == AST_STMT_IMPL && stmt->as.impl.type_param_count > 0);
}

static Token type_decl_name(const AstStmt *stmt) {
    return stmt->kind == AST_STMT_STRUCT_DECL ? stmt->as.struct_decl.name : stmt->as.enum_decl.name;
}

// names first, so fields and functions can use structs and enums declared further down
static bool declare_structs(Sema *sema, Scope *scopes, AstProgram *program) {
    size_t struct_count = 0;

    for (size_t i = 0; i < program->count; i++) {
        AstStmt *stmt = program->stmts[i];
        if (!is_type_decl(stmt))
            continue;

        Scope *globals = &scopes[stmt->module];
        bool is_pub = stmt->kind == AST_STMT_STRUCT_DECL ? stmt->as.struct_decl.is_pub : stmt->as.enum_decl.is_pub;
        sema->module = stmt->module;
        Token name = type_decl_name(stmt);
        bool is_packed = stmt->kind == AST_STMT_STRUCT_DECL && stmt->as.struct_decl.is_packed;
        if (is_template(stmt) && is_packed) {
            set_error(sema, name.line, name.column, "a packed struct cannot be generic");
            return false;
        }
        if (is_template(stmt)) {
            size_t count;
            const Token *params = type_params_of(stmt, &count);
            if (!distinct_type_params(sema, params, count))
                return false;
            Symbol symbol = {.name = name, .is_type = true, .is_pub = is_pub, .generic = stmt};
            if (!scope_add_symbol(sema, globals, symbol))
                return false;
            struct_count++;
            continue;
        }

        char label[256];
        Token full = type_label(sema, stmt, name, label, sizeof(label));
        Type type = stmt->kind == AST_STMT_STRUCT_DECL ? type_struct(full) : type_enum(full);
        Symbol symbol = {.name = name, .is_type = true, .is_pub = is_pub, .type = type};
        if (symbol.type == TYPE_UNKNOWN) {
            set_error(sema, name.line, name.column, "out of memory");
            return false;
        }
        if (!scope_add_symbol(sema, globals, symbol))
            return false;
        if (is_packed)
            type_set_packed(type);
        struct_count++;
    }

    sema->generics->type_count = struct_count;
    for (size_t i = 0; i < program->count; i++) {
        AstStmt *stmt = program->stmts[i];
        Scope *globals = &scopes[stmt->module];
        sema->module = stmt->module;
        if (is_template(stmt))
            continue;
        if (stmt->kind == AST_STMT_STRUCT_DECL &&
            !declare_struct_fields(sema, globals, stmt, lookup(globals, stmt->as.struct_decl.name)->type))
            return false;
        if (stmt->kind == AST_STMT_ENUM_DECL &&
            !declare_enum_variants(sema, globals, stmt, lookup(globals, stmt->as.enum_decl.name)->type))
            return false;
    }

    for (size_t i = 0; i < program->count; i++) {
        AstStmt *stmt = program->stmts[i];
        if (!is_type_decl(stmt) || is_template(stmt))
            continue;

        Token name = type_decl_name(stmt);
        sema->module = stmt->module;
        if (holds_itself(lookup(&scopes[stmt->module], name)->type, struct_count)) {
            set_error(sema, name.line, name.column, "%s '%.*s' contains itself",
                      stmt->kind == AST_STMT_STRUCT_DECL ? "struct" : "enum", (int)name.length, name.start);
            return false;
        }
    }

    return true;
}

// resolves the parameter and return types into a symbol for the function or method
static bool declare_signature(Sema *sema, Scope *globals, AstStmt *stmt, Symbol *out) {
    Token name = stmt->as.func_decl.name;
    Type return_type = TYPE_VOID;

    if (stmt->as.func_decl.has_return_type &&
        !resolve_type(sema, globals, stmt->as.func_decl.return_type, &return_type))
        return false;
    stmt->as.func_decl.resolved_return = return_type;

    size_t param_count = stmt->as.func_decl.param_count;
    Type *param_types = NULL;
    if (param_count > 0 && !(param_types = malloc(param_count * sizeof(Type)))) {
        set_error(sema, name.line, name.column, "out of memory");
        return false;
    }

    for (size_t p = 0; p < param_count; p++) {
        if (!resolve_type(sema, globals, stmt->as.func_decl.params[p].type, &param_types[p])) {
            free(param_types);
            return false;
        }
        stmt->as.func_decl.params[p].resolved_type = param_types[p];
    }

    *out = (Symbol){
        .name = name,
        .type = TYPE_FUNC,
        .return_type = return_type,
        .param_types = param_types,
        .param_count = param_count,
        .owner = stmt->as.func_decl.owner,
        .has_self = stmt->as.func_decl.has_self,
        .self_mutable = stmt->as.func_decl.self_mutable,
        .self_ref = stmt->as.func_decl.self_ref,
        .decl = stmt
    };
    return true;
}

// what c understands by value: numbers, bool, char and pointers. a str goes in as a nul ended copy
static bool c_type(Type type, bool is_param) {
    return type_is_integer(type) || type_is_float(type) || type == TYPE_BOOL || type == TYPE_CHAR ||
           type_kind(type) == TYPE_KIND_PTR || (is_param && type == TYPE_STR);
}

static bool c_signature(Sema *sema, const AstStmt *stmt, const Symbol *symbol) {
    // c hands over a bare char pointer, not a str with its length
    for (size_t i = 0; stmt->as.func_decl.body && i < symbol->param_count; i++) {
        if (symbol->param_types[i] == TYPE_STR) {
            Token param = stmt->as.func_decl.params[i].name;
            set_error(sema, param.line, param.column, "c cannot pass a str to nili, take *u8 instead");
            return false;
        }
    }
    Token name = stmt->as.func_decl.name;
    for (size_t i = 0; i < symbol->param_count; i++) {
        if (!c_type(symbol->param_types[i], true)) {
            Token param = stmt->as.func_decl.params[i].name;
            set_error(sema, param.line, param.column, "cannot pass %s to c, use numbers, bool, char, str or pointers",
                      type_name(symbol->param_types[i]));
            return false;
        }
    }
    if (symbol->return_type != TYPE_VOID && !c_type(symbol->return_type, false)) {
        set_error(sema, name.line, name.column, "cannot get %s back from c, use numbers, bool, char or pointers",
                  type_name(symbol->return_type));
        return false;
    }
    return true;
}

static bool declare_func(Sema *sema, Scope *builtins, Scope *globals, AstStmt *stmt) {
    Token name = stmt->as.func_decl.name;
    bool is_builtin = scope_find(builtins, name) != NULL;

    if (stmt->as.func_decl.is_ikwid && name.length == 5 && memcmp(name.start, "panic", 5) == 0)
        sema->panic_overridden = true;

    if (!stmt->as.func_decl.is_ikwid && is_builtin) {
        set_error(sema, name.line, name.column, "'%.*s' is a builtin, use ikwid func to override", (int)name.length, name.start);
        return false;
    }

    if (stmt->as.func_decl.is_extern && is_template(stmt)) {
        set_error(sema, name.line, name.column, "extern functions cannot be generic");
        return false;
    }

    // a generic function is resolved per copy, the symbol only points at it
    if (is_template(stmt)) {
        if (!distinct_type_params(sema, stmt->as.func_decl.type_params, stmt->as.func_decl.type_param_count))
            return false;
        if (is_word(name, "main")) {
            set_error(sema, name.line, name.column, "main cannot be generic");
            return false;
        }
        Symbol symbol = {.name = name, .type = TYPE_FUNC, .is_pub = stmt->as.func_decl.is_pub, .decl = stmt, .generic = stmt};
        return scope_add_symbol(sema, globals, symbol) != NULL;
    }

    Symbol symbol;
    if (!declare_signature(sema, globals, stmt, &symbol))
        return false;
    symbol.is_pub = stmt->as.func_decl.is_pub;
    if (stmt->as.func_decl.is_extern && !c_signature(sema, stmt, &symbol)) {
        free(symbol.param_types);
        return false;
    }

    if (!scope_add_symbol(sema, globals, symbol)) {
        free(symbol.param_types);
        return false;
    }
    return true;
}

static bool no_generic_methods(Sema *sema, const AstStmt *impl) {
    for (size_t i = 0; i < impl->as.impl.count; i++) {
        const AstStmt *method = impl->as.impl.methods[i];
        if (method->as.func_decl.type_param_count > 0) {
            Token name = method->as.func_decl.name;
            set_error(sema, name.line, name.column, "methods cannot have type parameters yet");
            return false;
        }
    }
    return true;
}

static AstStmt *generic_impl_method(const SemaGenerics *generics, const AstStmt *origin, Token name,
                                    const GenericImpl **impl_out) {
    for (size_t i = 0; i < generics->impl_count; i++) {
        const GenericImpl *impl = &generics->impls[i];
        for (size_t m = 0; impl->origin == origin && m < impl->impl->as.impl.count; m++) {
            AstStmt *method = impl->impl->as.impl.methods[m];
            if (same_name(method->as.func_decl.name, name)) {
                *impl_out = impl;
                return method;
            }
        }
    }
    return NULL;
}

// impl Name[T] keeps its methods aside, they are copied for each Name[...] that calls them
static bool declare_generic_impl(Sema *sema, AstStmt *impl, const Symbol *owner) {
    SemaGenerics *generics = sema->generics;
    Token name = impl->as.impl.name;
    size_t wanted;
    type_params_of(owner->generic, &wanted);
    if (!distinct_type_params(sema, impl->as.impl.type_params, impl->as.impl.type_param_count))
        return false;
    if (impl->as.impl.type_param_count != wanted) {
        set_error(sema, name.line, name.column, "impl %.*s needs %zu type parameters, like impl %.*s[T]",
                  (int)name.length, name.start, wanted, (int)name.length, name.start);
        return false;
    }

    for (size_t i = 0; i < impl->as.impl.count; i++) {
        Token method = impl->as.impl.methods[i]->as.func_decl.name;
        const GenericImpl *unused;
        bool twice = generic_impl_method(generics, owner->generic, method, &unused) != NULL;
        for (size_t j = 0; j < i; j++)
            twice = twice || same_name(impl->as.impl.methods[j]->as.func_decl.name, method);
        if (twice) {
            set_error(sema, method.line, method.column, "method '%.*s' is already declared for %.*s",
                      (int)method.length, method.start, (int)name.length, name.start);
            return false;
        }
    }

    if (generics->impl_count == generics->impl_capacity) {
        size_t new_cap = generics->impl_capacity == 0 ? 4 : generics->impl_capacity * 2;
        GenericImpl *grown = realloc(generics->impls, new_cap * sizeof(GenericImpl));
        if (!grown) {
            set_error(sema, name.line, name.column, "out of memory");
            return false;
        }
        generics->impls = grown;
        generics->impl_capacity = new_cap;
    }
    generics->impls[generics->impl_count++] = (GenericImpl){impl, owner->generic};
    return true;
}

static bool declare_methods(Sema *sema, Scope *builtins, Scope *globals, AstStmt *impl, uint32_t *next_id) {
    Token type_name_token = impl->as.impl.name;
    Symbol *owner = lookup(globals, type_name_token);

    if (!owner || !owner->is_type) {
        set_error(sema, type_name_token.line, type_name_token.column, "unknown type '%.*s'",
                  (int)type_name_token.length, type_name_token.start);
        return false;
    }

    if (!no_generic_methods(sema, impl))
        return false;
    if (owner->generic)
        return declare_generic_impl(sema, impl, owner);
    if (impl->as.impl.type_param_count > 0) {
        set_error(sema, type_name_token.line, type_name_token.column, "'%.*s' is not generic",
                  (int)type_name_token.length, type_name_token.start);
        return false;
    }

    for (size_t i = 0; i < impl->as.impl.count; i++) {
        AstStmt *method = impl->as.impl.methods[i];
        Token name = method->as.func_decl.name;
        method->as.func_decl.owner = owner->type;
        method->as.func_decl.id = (*next_id)++;

        if (find_method(globals, owner->type, name)) {
            set_error(sema, name.line, name.column, "method '%.*s' is already declared for %s",
                      (int)name.length, name.start, type_name(owner->type));
            return false;
        }

        Symbol symbol;
        if (!declare_signature(sema, globals, method, &symbol))
            return false;

        // methods never clash with plain names, find_method already ruled out a second one
        if (!scope_push(sema, builtins, symbol)) {
            free(symbol.param_types);
            return false;
        }
    }
    return true;
}

// functions are collected first so they can be called before they appear.
// ids follow the source, which is also the order lowering puts them in
static bool declare_funcs(Sema *sema, Scope *builtins, Scope *scopes, AstProgram *program) {
    uint32_t next_id = 0;

    for (size_t i = 0; i < program->count; i++) {
        AstStmt *stmt = program->stmts[i];
        Scope *globals = &scopes[stmt->module];
        sema->module = stmt->module;

        if (stmt->kind == AST_STMT_FUNC_DECL) {
            if (!is_template(stmt))
                stmt->as.func_decl.id = next_id++;
            if (!declare_func(sema, builtins, globals, stmt))
                return false;
        } else if (stmt->kind == AST_STMT_IMPL && !declare_methods(sema, builtins, globals, stmt, &next_id)) {
            return false;
        }
    }

    sema->generics->next_id = next_id;
    return true;
}

// self: 0 for String.name(), 1 for self, 2 for mut self
static bool add_string_method(Sema *sema, Scope *scope, const char *name, int self, const Type *params, size_t count,
                              Type return_type) {
    if (!add_builtin(sema, scope, name, false, params, count, return_type))
        return false;

    Symbol *added = &scope->symbols[scope->count - 1];
    added->owner = TYPE_STRING;
    added->has_self = self > 0;
    added->self_mutable = self == 2;
    return true;
}

// String and its methods live in the c runtime, they only borrow the strings they are given
static bool add_string(Sema *sema, Scope *scope) {
    Symbol type = {.name = {TOKEN_IDENTIFIER, "String", 6, 0, 0}, .is_type = true, .type = TYPE_STRING};
    Type text[] = {TYPE_STR};
    Type c[] = {TYPE_CHAR};
    Type range[] = {TYPE_INT, TYPE_INT};
    Type found = type_option(TYPE_INT);
    Type chars = type_vec(TYPE_CHAR);
    Type bytes = type_vec(TYPE_U8);
    Type c_bytes = type_ptr(TYPE_U8);
    if (found == TYPE_UNKNOWN || chars == TYPE_UNKNOWN || bytes == TYPE_UNKNOWN || c_bytes == TYPE_UNKNOWN) {
        set_error(sema, 0, 0, "out of memory");
        return false;
    }

    return scope_add_symbol(sema, scope, type) &&
           add_string_method(sema, scope, "new", 0, NULL, 0, TYPE_STRING) &&
           add_string_method(sema, scope, "from", 0, text, 1, TYPE_STRING) &&
           add_string_method(sema, scope, "push", 2, text, 1, TYPE_VOID) &&
           add_string_method(sema, scope, "push_char", 2, c, 1, TYPE_VOID) &&
           add_string_method(sema, scope, "contains", 1, text, 1, TYPE_BOOL) &&
           add_string_method(sema, scope, "find", 1, text, 1, found) &&
           add_string_method(sema, scope, "slice", 1, range, 2, TYPE_STRING) &&
           add_string_method(sema, scope, "clone", 1, NULL, 0, TYPE_STRING) &&
           add_string_method(sema, scope, "chars", 1, NULL, 0, chars) &&
           add_string_method(sema, scope, "bytes", 1, NULL, 0, bytes) &&
           add_string_method(sema, scope, "as_ptr", 1, NULL, 0, c_bytes);
}

// input, files and arguments, all in the c runtime
static bool add_io(Sema *sema, Scope *scope) {
    Type text[] = {TYPE_STR, TYPE_STR};
    Type index[] = {TYPE_INT};
    Type line = type_option(TYPE_STRING);
    Type contents = type_result(TYPE_STRING, TYPE_STRING);
    Type written = type_result(TYPE_INT, TYPE_STRING);
    if (line == TYPE_UNKNOWN || contents == TYPE_UNKNOWN || written == TYPE_UNKNOWN) {
        set_error(sema, 0, 0, "out of memory");
        return false;
    }

    Type parsed_int = type_option(TYPE_INT);
    Type parsed_float = type_option(TYPE_FLOAT);
    // a nul ended string from c
    Type c_text = type_ptr(TYPE_U8);
    if (parsed_int == TYPE_UNKNOWN || parsed_float == TYPE_UNKNOWN || c_text == TYPE_UNKNOWN) {
        set_error(sema, 0, 0, "out of memory");
        return false;
    }

    return add_builtin(sema, scope, "parse_int", false, text, 1, parsed_int) &&
           add_builtin(sema, scope, "parse_float", false, text, 1, parsed_float) &&
           add_builtin(sema, scope, "read_line", false, NULL, 0, line) &&
           add_builtin(sema, scope, "read_file", false, text, 1, contents) &&
           add_builtin(sema, scope, "write_file", false, text, 2, written) &&
           add_builtin(sema, scope, "arg_count", false, NULL, 0, TYPE_INT) &&
           add_builtin(sema, scope, "arg", false, index, 1, TYPE_STRING) &&
           add_builtin(sema, scope, "from_c", false, &c_text, 1, TYPE_STRING) &&
           add_builtin(sema, scope, "is_null", false, NULL, 0, TYPE_BOOL) &&
           add_builtin(sema, scope, "ptr_from", false, NULL, 0, TYPE_UNKNOWN) &&
           add_builtin(sema, scope, "asm", false, NULL, 0, TYPE_UNKNOWN);
}

bool sema_check(Sema *sema, AstProgram *program) {
    sema->had_error = false;
    sema->error_count = 0;
    sema->error_line = 0;
    sema->error_column = 0;
    sema->error_message[0] = '\0';
    sema->loop_depth = 0;
    sema->defer_depth = 0;
    sema->ikwid_depth = 0;

    sema->panic_overridden = false;

    sema->module = 0;
    Scope builtins = {0};
    size_t module_count = program->module_count > 0 ? program->module_count : 1;
    Scope *scopes = calloc(module_count, sizeof(Scope));
    if (!scopes) {
        set_error(sema, 0, 0, "out of memory");
        return false;
    }
    for (size_t m = 0; m < module_count; m++)
        scopes[m].parent = &builtins;
    Type panic_params[] = {TYPE_STR};
    SemaGenerics generics = {.program = program, .scopes = scopes, .scope_count = module_count};
    sema->generics = &generics;

    bool ok = add_builtin(sema, &builtins, "print", true, NULL, 0, TYPE_VOID) &&
              add_builtin(sema, &builtins, "panic", false, panic_params, 1, TYPE_VOID) &&
              add_builtin(sema, &builtins, "len", false, NULL, 0, TYPE_INT) &&
              add_builtin(sema, &builtins, "box", false, NULL, 0, TYPE_UNKNOWN) &&
              add_string(sema, &builtins) &&
              add_io(sema, &builtins) &&
              add_builtin(sema, &builtins, "abs", false, NULL, 0, TYPE_UNKNOWN) &&
              add_builtin(sema, &builtins, "min", false, NULL, 0, TYPE_UNKNOWN) &&
              add_builtin(sema, &builtins, "max", false, NULL, 0, TYPE_UNKNOWN) &&
              add_builtin(sema, &builtins, "wrapping_add", false, NULL, 0, TYPE_UNKNOWN) &&
              add_builtin(sema, &builtins, "wrapping_sub", false, NULL, 0, TYPE_UNKNOWN) &&
              add_builtin(sema, &builtins, "wrapping_mul", false, NULL, 0, TYPE_UNKNOWN) &&
              add_builtin(sema, &builtins, "to_string", false, NULL, 0, TYPE_STRING) &&
              declare_structs(sema, scopes, program) &&
              declare_funcs(sema, &builtins, scopes, program);

    // copies of generics land after the program, they are checked last
    size_t written = program->count;
    bool all_ok = ok;
    for (size_t i = 0; ok && i < written; i++) {
        AstStmt *stmt = program->stmts[i];
        sema->module = stmt->module;
        sema->loop_depth = 0;
        sema->defer_depth = 0;
        sema->ikwid_depth = 0;
        // an imported file only declares things, its globals are set up before main in import order
        bool declares = stmt->kind == AST_STMT_FUNC_DECL || stmt->kind == AST_STMT_STRUCT_DECL ||
                        stmt->kind == AST_STMT_ENUM_DECL || stmt->kind == AST_STMT_IMPL || stmt->kind == AST_STMT_IMPORT ||
                        stmt->kind == AST_STMT_VAR_DECL;
        if (stmt->module != 0 && !declares) {
            set_error(sema, stmt->line, stmt->column,
                      "an imported file can only declare functions, structs, enums, impls and variables");
            ok = false;
        }
        ok = ok && check_stmt(sema, &scopes[stmt->module], stmt, TYPE_UNKNOWN);

        // functions do not lean on each other's bodies, so checking goes on with the next one.
        // a broken global would only bring a flood of unknown names, so that stops it
        bool independent = stmt->kind == AST_STMT_FUNC_DECL || stmt->kind == AST_STMT_IMPL;
        if (!ok && independent && sema->error_count < SEMA_MAX_ERRORS) {
            all_ok = false;
            ok = true;
            sema->had_error = false;
        }
    }
    ok = ok && all_ok;
    sema->had_error = !ok;

    // checking one copy can make more, so the count is read again every round
    for (size_t i = 0; ok && i < generics.count; i++) {
        Instance *instance = generics.instances[i];
        if (instance->checked)
            continue;
        instance->checked = true;
        sema->module = instance->decl->module;
        ok = check_func_body(sema, &instance->scope, instance->decl, &instance->symbol);
    }
    ok = ok && check_lends(sema);
    free(generics.lends);

    for (size_t i = 0; i < generics.count; i++) {
        scope_free(&generics.instances[i]->scope);
        free(generics.instances[i]->symbol.param_types);
        free(generics.instances[i]->args);
        free(generics.instances[i]);
    }
    free(generics.instances);
    free(generics.impls);
    sema->generics = NULL;
    for (size_t m = 0; m < module_count; m++)
        scope_free(&scopes[m]);
    free(scopes);
    scope_free(&builtins);
    return ok;
}