#include <nili/type.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static TypeInfo *compounds;
static size_t compound_count;
static size_t compound_capacity;

const char *type_name(Type type) {
    switch (type) {
        case TYPE_UNKNOWN: return "unknown";
        case TYPE_VOID: return "void";
        case TYPE_INT: return "int";
        case TYPE_UINT: return "uint";
        case TYPE_FLOAT: return "float";
        case TYPE_BOOL: return "bool";
        case TYPE_CHAR: return "char";
        case TYPE_STR: return "str";
        case TYPE_FUNC: return "func";
    }

    const TypeInfo *info = type_info(type);
    return info ? info->name : "unknown";
}

bool type_from_token(TokenType token_type, Type *out) {
    switch (token_type) {
        case TOKEN_TYPE_INT: *out = TYPE_INT; return true;
        case TOKEN_TYPE_UINT: *out = TYPE_UINT; return true;
        case TOKEN_TYPE_FLOAT: *out = TYPE_FLOAT; return true;
        case TOKEN_TYPE_BOOL: *out = TYPE_BOOL; return true;
        case TOKEN_TYPE_CHAR: *out = TYPE_CHAR; return true;
        case TOKEN_TYPE_STR: *out = TYPE_STR; return true;
        default: return false;
    }
}

const TypeInfo *type_info(Type type) {
    if (type < TYPE_FIRST_COMPOUND || type - TYPE_FIRST_COMPOUND >= compound_count)
        return NULL;
    return &compounds[type - TYPE_FIRST_COMPOUND];
}

TypeKind type_kind(Type type) {
    const TypeInfo *info = type_info(type);
    return info ? info->kind : TYPE_KIND_BASIC;
}

static Type add_compound(TypeInfo info) {
    if (!info.name)
        return TYPE_UNKNOWN;

    if (compound_count == compound_capacity) {
        size_t new_cap = compound_capacity == 0 ? 16 : compound_capacity * 2;
        TypeInfo *grown = realloc(compounds, new_cap * sizeof(TypeInfo));
        if (!grown) {
            free(info.name);
            return TYPE_UNKNOWN;
        }
        compounds = grown;
        compound_capacity = new_cap;
    }

    compounds[compound_count] = info;
    return (Type)(TYPE_FIRST_COMPOUND + compound_count++);
}

// the same shape always gives the same index, so types compare with ==
static Type intern(TypeInfo info) {
    for (size_t i = 0; i < compound_count; i++) {
        TypeInfo *other = &compounds[i];
        if (other->kind == info.kind && other->kind != TYPE_KIND_STRUCT &&
            other->elem == info.elem && other->length == info.length) {
            free(info.name);
            return (Type)(TYPE_FIRST_COMPOUND + i);
        }
    }

    return add_compound(info);
}

static char *array_name(Type elem, uint64_t length) {
    const char *format = "[%s; %" PRIu64 "]";
    int size = snprintf(NULL, 0, format, type_name(elem), length);
    char *name = malloc((size_t)size + 1);
    if (name)
        snprintf(name, (size_t)size + 1, format, type_name(elem), length);
    return name;
}

static char *prefixed_name(const char *prefix, Type elem) {
    const char *inner = type_name(elem);
    char *name = malloc(strlen(prefix) + strlen(inner) + 1);
    if (name) {
        strcpy(name, prefix);
        strcat(name, inner);
    }
    return name;
}

Type type_array(Type elem, uint64_t length) {
    TypeInfo info = {.kind = TYPE_KIND_ARRAY, .elem = elem, .length = length};
    info.name = array_name(elem, length);
    return intern(info);
}

Type type_ptr(Type elem) {
    TypeInfo info = {.kind = TYPE_KIND_PTR, .elem = elem};
    info.name = prefixed_name("*", elem);
    return intern(info);
}

Type type_slice(Type elem) {
    TypeInfo info = {.kind = TYPE_KIND_SLICE, .elem = elem};
    info.name = prefixed_name("[]", elem);
    return intern(info);
}

Type type_struct(Token name) {
    TypeInfo info = {.kind = TYPE_KIND_STRUCT, .name = malloc(name.length + 1)};
    if (info.name) {
        memcpy(info.name, name.start, name.length);
        info.name[name.length] = '\0';
    }
    return add_compound(info);
}

bool type_set_fields(Type type, const Token *names, const Type *types, size_t count) {
    TypeInfo *info = &compounds[type - TYPE_FIRST_COMPOUND];
    if (count == 0)
        return true;

    info->field_names = malloc(count * sizeof(Token));
    info->field_types = malloc(count * sizeof(Type));
    if (!info->field_names || !info->field_types) {
        free(info->field_names);
        free(info->field_types);
        info->field_names = NULL;
        info->field_types = NULL;
        return false;
    }

    memcpy(info->field_names, names, count * sizeof(Token));
    memcpy(info->field_types, types, count * sizeof(Type));
    info->field_count = count;
    return true;
}
