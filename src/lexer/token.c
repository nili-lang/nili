
#include <nili/token.h>

const char *token_type_name(TokenType type) {
    static const char *names[] = {
        [TOKEN_ERROR] = "ERROR",
        [TOKEN_EOF] = "EOF",

        [TOKEN_IDENTIFIER] = "IDENTIFIER",
        [TOKEN_INTEGER] = "INTEGER",
        [TOKEN_FLOAT] = "FLOAT",
        [TOKEN_STRING] = "STRING",
        [TOKEN_CHAR] = "CHAR",

        [TOKEN_KW_FUNC] = "KW_FUNC",
        [TOKEN_KW_IKWID] = "KW_IKWID",
        [TOKEN_KW_MUT] = "KW_MUT",
        [TOKEN_KW_IF] = "KW_IF",
        [TOKEN_KW_ELSE] = "KW_ELSE",
        [TOKEN_KW_RETURN] = "KW_RETURN",
        [TOKEN_KW_TRUE] = "KW_TRUE",
        [TOKEN_KW_FALSE] = "KW_FALSE",
        [TOKEN_KW_WHILE] = "KW_WHILE",
        [TOKEN_KW_BREAK] = "KW_BREAK",
        [TOKEN_KW_CONTINUE] = "KW_CONTINUE",
        [TOKEN_KW_FOR] = "KW_FOR",
        [TOKEN_KW_IN] = "KW_IN",
        [TOKEN_KW_STRUCT] = "KW_STRUCT",
        [TOKEN_KW_IMPL] = "KW_IMPL",
        [TOKEN_KW_ENUM] = "KW_ENUM",
        [TOKEN_KW_MATCH] = "KW_MATCH",
        [TOKEN_KW_DEFER] = "KW_DEFER",
        [TOKEN_KW_IMPORT] = "KW_IMPORT",
        [TOKEN_KW_PUB] = "KW_PUB",
        [TOKEN_KW_EXTERN] = "KW_EXTERN",

        [TOKEN_TYPE_INT] = "TYPE_INT",
        [TOKEN_TYPE_UINT] = "TYPE_UINT",
        [TOKEN_TYPE_FLOAT] = "TYPE_FLOAT",
        [TOKEN_TYPE_STR] = "TYPE_STR",
        [TOKEN_TYPE_BOOL] = "TYPE_BOOL",
        [TOKEN_TYPE_CHAR] = "TYPE_CHAR",

        [TOKEN_PLUS] = "PLUS",
        [TOKEN_MINUS] = "MINUS",
        [TOKEN_STAR] = "STAR",
        [TOKEN_SLASH] = "SLASH",
        [TOKEN_PERCENT] = "PERCENT",
        [TOKEN_PIPE] = "PIPE",
        [TOKEN_CARET] = "CARET",
        [TOKEN_LESS_LESS] = "LESS_LESS",
        [TOKEN_GREATER_GREATER] = "GREATER_GREATER",

        [TOKEN_EQUAL] = "EQUAL",
        [TOKEN_EQUAL_EQUAL] = "EQUAL_EQUAL",
        [TOKEN_BANG_EQUAL] = "BANG_EQUAL",
        [TOKEN_LESS] = "LESS",
        [TOKEN_GREATER] = "GREATER",
        [TOKEN_LESS_EQUAL] = "LESS_EQUAL",
        [TOKEN_GREATER_EQUAL] = "GREATER_EQUAL",

        [TOKEN_PLUS_EQUAL] = "PLUS_EQUAL",
        [TOKEN_MINUS_EQUAL] = "MINUS_EQUAL",
        [TOKEN_STAR_EQUAL] = "STAR_EQUAL",
        [TOKEN_SLASH_EQUAL] = "SLASH_EQUAL",
        [TOKEN_PERCENT_EQUAL] = "PERCENT_EQUAL",
        [TOKEN_AMP_EQUAL] = "AMP_EQUAL",
        [TOKEN_PIPE_EQUAL] = "PIPE_EQUAL",
        [TOKEN_CARET_EQUAL] = "CARET_EQUAL",
        [TOKEN_LESS_LESS_EQUAL] = "LESS_LESS_EQUAL",
        [TOKEN_GREATER_GREATER_EQUAL] = "GREATER_GREATER_EQUAL",

        [TOKEN_AND_AND] = "AND_AND",
        [TOKEN_AMP] = "AMP",
        [TOKEN_PIPE_PIPE] = "PIPE_PIPE",
        [TOKEN_BANG] = "BANG",
        [TOKEN_QUESTION] = "QUESTION",

        [TOKEN_LEFT_BRACE] = "LEFT_BRACE",
        [TOKEN_RIGHT_BRACE] = "RIGHT_BRACE",
        [TOKEN_LEFT_PAREN] = "LEFT_PAREN",
        [TOKEN_RIGHT_PAREN] = "RIGHT_PAREN",
        [TOKEN_LEFT_BRACKET] = "LEFT_BRACKET",
        [TOKEN_RIGHT_BRACKET] = "RIGHT_BRACKET",
        [TOKEN_COMMA] = "COMMA",
        [TOKEN_COLON] = "COLON",
        [TOKEN_SEMICOLON] = "SEMICOLON",
        [TOKEN_ARROW] = "ARROW",
        [TOKEN_FAT_ARROW] = "FAT_ARROW",
        [TOKEN_DOT] = "DOT",
        [TOKEN_DOT_DOT] = "DOT_DOT",
        [TOKEN_DOT_DOT_EQUAL] = "DOT_DOT_EQUAL"
    };

    if ((unsigned)type >= sizeof(names) / sizeof(names[0]))
        return "UNKNOWN";

    return names[type] ? names[type] : "UNKNOWN";
}
