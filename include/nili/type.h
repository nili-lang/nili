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
    TYPE_FUNC,
    TYPE_FIRST_COMPOUND
};

typedef enum {
    TYPE_KIND_BASIC,
    TYPE_KIND_ARRAY,
    // a read only view {ptr, len} into an array
    TYPE_KIND_SLICE,
    // only used inside the compiler for addresses in the ir
    TYPE_KIND_PTR
} TypeKind;

typedef struct {
    TypeKind kind;
    char *name;
    Type elem;
    uint64_t length;
} TypeInfo;

const char *type_name(Type type);
bool type_from_token(TokenType token_type, Type *out);

TypeKind type_kind(Type type);
// null for basic types
const TypeInfo *type_info(Type type);

// these return TYPE_UNKNOWN when out of memory
Type type_array(Type elem, uint64_t length);
Type type_ptr(Type elem);
Type type_slice(Type elem);

// forgets every compound type, sema calls it before checking a program
void type_reset(void);

#endif
