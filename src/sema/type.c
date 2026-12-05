#include <nili/type.h>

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

    return "unknown";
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
