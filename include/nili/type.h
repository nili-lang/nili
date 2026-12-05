#ifndef NILI_TYPE_H
#define NILI_TYPE_H

#include <stdbool.h>

#include <nili/token.h>

typedef enum {
    TYPE_UNKNOWN,
    TYPE_VOID,
    TYPE_INT,
    TYPE_UINT,
    TYPE_FLOAT,
    TYPE_BOOL,
    TYPE_CHAR,
    TYPE_STR,
    TYPE_FUNC
} Type;

const char *type_name(Type type);
bool type_from_token(TokenType token_type, Type *out);

#endif
