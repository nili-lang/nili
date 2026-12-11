#ifndef NILI_TYPE_H
#define NILI_TYPE_H

#include <stdbool.h>
#include <stdint.h>

#include <nili/token.h>

// a type is an index, the basic ones are fixed and compound ones live in a table
typedef uint32_t Type;

enum {
    TYPE_UNKNOWN,
    TYPE_VOID,
    TYPE_INT,
    TYPE_UINT,
    TYPE_FLOAT,
    TYPE_BOOL,
    TYPE_CHAR,
    TYPE_STR,
    // an owned, growable string {ptr, len, cap}, str is a view
    TYPE_STRING,
    TYPE_FUNC,
    // sized numbers, i64 u64 and f64 are int uint and float
    TYPE_I8,
    TYPE_I16,
    TYPE_I32,
    TYPE_U8,
    TYPE_U16,
    TYPE_U32,
    TYPE_F32,
    TYPE_FIRST_COMPOUND
};

typedef enum {
    TYPE_KIND_BASIC,
    TYPE_KIND_ARRAY,
    // a read only view {ptr, len} into an array
    TYPE_KIND_SLICE,
    TYPE_KIND_STRUCT,
    // a tag plus the values of every variant side by side in field_types
    TYPE_KIND_ENUM,
    // an owned pointer to one elem on the heap
    TYPE_KIND_BOX,
    // a growable list {ptr, len, cap} of elem on the heap
    TYPE_KIND_VEC,
    // a hash map {entries, len, cap} from key to elem
    TYPE_KIND_MAP,
    TYPE_KIND_REF,
    // only used inside the compiler for addresses in the ir
    TYPE_KIND_PTR
} TypeKind;

typedef enum {
    TYPE_GENERIC_NONE,
    TYPE_GENERIC_OPTION,
    TYPE_GENERIC_RESULT
} TypeGeneric;

typedef struct {
    TypeKind kind;
    char *name;
    Type elem;
    uint64_t length;
    // &mut references
    bool mutable;
    // Option[elem] and Result[elem, error] are enums made once per type argument
    TypeGeneric generic;
    Type error;
    // maps
    Type key;

    // a packed struct has no padding, its fields can sit on any byte
    bool is_packed;

    // structs, and enums without the names. the names point into the source
    Token *field_names;
    Type *field_types;
    size_t field_count;

    // structs and enums made from a generic declaration: that declaration and the types it was given
    const void *origin;
    Type *args;
    size_t arg_count;

    // enums only, variant i owns field_types[variant_starts[i]] and the next variant_sizes[i]
    Token *variant_names;
    uint32_t *variant_starts;
    uint32_t *variant_sizes;
    size_t variant_count;
} TypeInfo;

const char *type_name(Type type);
// i8 ... u64, f32 and f64 are plain names, not keywords
bool type_from_word(Token name, Type *out);
bool type_is_integer(Type type);
bool type_is_signed(Type type);
bool type_is_float(Type type);
unsigned type_bits(Type type);
bool type_from_token(TokenType token_type, Type *out);

TypeKind type_kind(Type type);
// null for basic types
const TypeInfo *type_info(Type type);

// these return TYPE_UNKNOWN when out of memory
Type type_array(Type elem, uint64_t length);
Type type_ptr(Type elem);
Type type_slice(Type elem);
Type type_box(Type elem);
Type type_vec(Type elem);
Type type_map(Type key, Type value);
Type type_ref(Type elem, bool mutable);

// owned values free memory when they go away, so they move instead of being copied
bool type_owned(Type type);

// structs are told apart by declaration, not by shape, so each call makes a new type.
// the fields come later because they may name structs declared further down
Type type_struct(Token name);
bool type_set_fields(Type type, const Token *names, const Type *types, size_t count);
void type_set_packed(Type type);

// the same goes for enums. sizes holds how many values each variant has, types all of them in order
Type type_enum(Token name);

// a struct or enum made from the generic declaration origin, named like Pair[int, str]
Type type_instance(TypeKind kind, Token name, const void *origin, const Type *args, size_t count);
Type type_option(Type elem);
Type type_result(Type elem, Type error);
bool type_set_variants(Type type, const Token *names, const uint32_t *sizes, size_t count, const Type *types);

#endif
