#include <nili/type.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// each info has its own allocation, so pointers from type_info stay valid when the table grows
static TypeInfo **compounds;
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
        case TYPE_STRING: return "String";
        case TYPE_FUNC: return "func";
        case TYPE_I8: return "i8";
        case TYPE_I16: return "i16";
        case TYPE_I32: return "i32";
        case TYPE_U8: return "u8";
        case TYPE_U16: return "u16";
        case TYPE_U32: return "u32";
        case TYPE_F32: return "f32";
    }

    const TypeInfo *info = type_info(type);
    return info ? info->name : "unknown";
}

bool type_from_word(Token name, Type *out) {
    static const struct {
        const char *name;
        Type type;
    } words[] = {
        {"i8", TYPE_I8},   {"i16", TYPE_I16}, {"i32", TYPE_I32}, {"i64", TYPE_INT},  {"u8", TYPE_U8},
        {"u16", TYPE_U16}, {"u32", TYPE_U32}, {"u64", TYPE_UINT}, {"f32", TYPE_F32}, {"f64", TYPE_FLOAT},
    };
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
        if (name.length == strlen(words[i].name) && memcmp(name.start, words[i].name, name.length) == 0) {
            *out = words[i].type;
            return true;
        }
    }
    return false;
}

bool type_is_integer(Type type) {
    return type == TYPE_INT || type == TYPE_UINT || (type >= TYPE_I8 && type <= TYPE_U32);
}

bool type_is_signed(Type type) {
    return type == TYPE_INT || type == TYPE_I8 || type == TYPE_I16 || type == TYPE_I32;
}

bool type_is_float(Type type) {
    return type == TYPE_FLOAT || type == TYPE_F32;
}

unsigned type_bits(Type type) {
    switch (type) {
        case TYPE_I8:
        case TYPE_U8: return 8;
        case TYPE_I16:
        case TYPE_U16: return 16;
        case TYPE_I32:
        case TYPE_U32:
        case TYPE_F32: return 32;
        default: return 64;
    }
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
    return compounds[type - TYPE_FIRST_COMPOUND];
}

TypeKind type_kind(Type type) {
    const TypeInfo *info = type_info(type);
    return info ? info->kind : TYPE_KIND_BASIC;
}

static Type add_compound(TypeInfo info) {
    if (!info.name)
        return TYPE_UNKNOWN;

    TypeInfo *stored = malloc(sizeof(TypeInfo));
    if (!stored) {
        free(info.name);
        return TYPE_UNKNOWN;
    }

    if (compound_count == compound_capacity) {
        size_t new_cap = compound_capacity == 0 ? 16 : compound_capacity * 2;
        TypeInfo **grown = realloc(compounds, new_cap * sizeof(TypeInfo *));
        if (!grown) {
            free(info.name);
            free(stored);
            return TYPE_UNKNOWN;
        }
        compounds = grown;
        compound_capacity = new_cap;
    }

    *stored = info;
    compounds[compound_count] = stored;
    return (Type)(TYPE_FIRST_COMPOUND + compound_count++);
}

// the same shape always gives the same index, so types compare with ==
static Type intern(TypeInfo info) {
    for (size_t i = 0; i < compound_count; i++) {
        TypeInfo *other = compounds[i];
        bool nominal = other->kind == TYPE_KIND_STRUCT || (other->kind == TYPE_KIND_ENUM && !other->generic);
        if (other->kind == info.kind && !nominal && other->generic == info.generic &&
            other->elem == info.elem && other->error == info.error && other->key == info.key &&
            other->length == info.length &&
            other->mutable == info.mutable) {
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

// a box ends the search, so recursive types through a box do not loop
bool type_owned(Type type) {
    if (type == TYPE_STRING)
        return true;

    const TypeInfo *info = type_info(type);
    if (!info)
        return false;

    switch (info->kind) {
        case TYPE_KIND_BOX:
        case TYPE_KIND_VEC:
        case TYPE_KIND_MAP:
            return true;
        case TYPE_KIND_ARRAY:
            return type_owned(info->elem);
        case TYPE_KIND_STRUCT:
        case TYPE_KIND_ENUM:
            for (size_t i = 0; i < info->field_count; i++) {
                if (type_owned(info->field_types[i]))
                    return true;
            }
            return false;
        default:
            return false;
    }
}

Type type_box(Type elem) {
    char name[256];
    snprintf(name, sizeof(name), "Box[%s]", type_name(elem));
    TypeInfo info = {.kind = TYPE_KIND_BOX, .elem = elem, .name = malloc(strlen(name) + 1)};
    if (info.name)
        strcpy(info.name, name);
    return intern(info);
}

Type type_vec(Type elem) {
    char name[256];
    snprintf(name, sizeof(name), "Vec[%s]", type_name(elem));
    TypeInfo info = {.kind = TYPE_KIND_VEC, .elem = elem, .name = malloc(strlen(name) + 1)};
    if (info.name)
        strcpy(info.name, name);
    return intern(info);
}

Type type_map(Type key, Type value) {
    char name[512];
    snprintf(name, sizeof(name), "Map[%s, %s]", type_name(key), type_name(value));
    TypeInfo info = {.kind = TYPE_KIND_MAP, .key = key, .elem = value, .name = malloc(strlen(name) + 1)};
    if (info.name)
        strcpy(info.name, name);
    return intern(info);
}

Type type_ref(Type elem, bool mutable) {
    TypeInfo info = {.kind = TYPE_KIND_REF, .elem = elem, .mutable = mutable};
    info.name = prefixed_name(mutable ? "&mut " : "&", elem);
    return intern(info);
}

Type type_slice(Type elem) {
    TypeInfo info = {.kind = TYPE_KIND_SLICE, .elem = elem};
    info.name = prefixed_name("[]", elem);
    return intern(info);
}

static Type named(TypeKind kind, Token name) {
    TypeInfo info = {.kind = kind, .name = malloc(name.length + 1)};
    if (info.name) {
        memcpy(info.name, name.start, name.length);
        info.name[name.length] = '\0';
    }
    return add_compound(info);
}

Type type_struct(Token name) {
    return named(TYPE_KIND_STRUCT, name);
}

Type type_enum(Token name) {
    return named(TYPE_KIND_ENUM, name);
}

Type type_instance(TypeKind kind, Token name, const void *origin, const Type *args, size_t count) {
    size_t length = name.length + 3;
    for (size_t i = 0; i < count; i++)
        length += strlen(type_name(args[i])) + 2;

    TypeInfo info = {.kind = kind, .origin = origin, .name = malloc(length), .args = malloc((count + 1) * sizeof(Type))};
    if (!info.name || !info.args) {
        free(info.name);
        free(info.args);
        return TYPE_UNKNOWN;
    }

    size_t used = (size_t)snprintf(info.name, length, "%.*s[", (int)name.length, name.start);
    for (size_t i = 0; i < count; i++)
        used += (size_t)snprintf(info.name + used, length - used, "%s%s", i > 0 ? ", " : "", type_name(args[i]));
    snprintf(info.name + used, length - used, "]");
    memcpy(info.args, args, count * sizeof(Type));
    info.arg_count = count;

    Type type = add_compound(info);
    if (type == TYPE_UNKNOWN)
        free(info.args);
    return type;
}

static Token word(const char *text) {
    return (Token){.type = TOKEN_IDENTIFIER, .start = text, .length = strlen(text)};
}

// the variants are filled in only the first time, interning hands back the same type later
static Type generic_enum(TypeGeneric generic, Type elem, Type error, const char *name,
                         const char *first, const char *second, const Type *types, uint32_t first_size) {
    size_t before = compound_count;
    TypeInfo info = {.kind = TYPE_KIND_ENUM, .generic = generic, .elem = elem, .error = error};
    info.name = malloc(strlen(name) + 1);
    if (info.name)
        strcpy(info.name, name);

    Type type = intern(info);
    if (type == TYPE_UNKNOWN || compound_count == before)
        return type;

    Token names[] = {word(first), word(second)};
    uint32_t sizes[] = {first_size, 1};
    return type_set_variants(type, names, sizes, 2, types) ? type : TYPE_UNKNOWN;
}

Type type_option(Type elem) {
    char name[256];
    snprintf(name, sizeof(name), "Option[%s]", type_name(elem));
    return generic_enum(TYPE_GENERIC_OPTION, elem, TYPE_UNKNOWN, name, "None", "Some", &elem, 0);
}

Type type_result(Type elem, Type error) {
    char name[256];
    snprintf(name, sizeof(name), "Result[%s, %s]", type_name(elem), type_name(error));
    Type types[] = {elem, error};
    return generic_enum(TYPE_GENERIC_RESULT, elem, error, name, "Ok", "Err", types, 1);
}

bool type_set_variants(Type type, const Token *names, const uint32_t *sizes, size_t count, const Type *types) {
    TypeInfo *info = compounds[type - TYPE_FIRST_COMPOUND];
    size_t total = 0;
    for (size_t i = 0; i < count; i++)
        total += sizes[i];

    info->variant_names = malloc((count + 1) * sizeof(Token));
    info->variant_starts = malloc((count + 1) * sizeof(uint32_t));
    info->variant_sizes = malloc((count + 1) * sizeof(uint32_t));
    info->field_types = malloc((total + 1) * sizeof(Type));
    if (!info->variant_names || !info->variant_starts || !info->variant_sizes || !info->field_types) {
        free(info->variant_names);
        free(info->variant_starts);
        free(info->variant_sizes);
        free(info->field_types);
        info->variant_names = NULL;
        info->variant_starts = NULL;
        info->variant_sizes = NULL;
        info->field_types = NULL;
        return false;
    }

    uint32_t start = 0;
    for (size_t i = 0; i < count; i++) {
        info->variant_names[i] = names[i];
        info->variant_starts[i] = start;
        info->variant_sizes[i] = sizes[i];
        start += sizes[i];
    }
    memcpy(info->field_types, types, total * sizeof(Type));
    info->field_count = total;
    info->variant_count = count;
    return true;
}

void type_set_packed(Type type) {
    compounds[type - TYPE_FIRST_COMPOUND]->is_packed = true;
}

bool type_set_fields(Type type, const Token *names, const Type *types, size_t count) {
    TypeInfo *info = compounds[type - TYPE_FIRST_COMPOUND];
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
