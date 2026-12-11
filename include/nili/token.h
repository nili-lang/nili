
#ifndef NILI_TOKEN_H
#define NILI_TOKEN_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    TOKEN_ERROR,
    TOKEN_EOF,

    // Identifiers and literals
    TOKEN_IDENTIFIER,
    TOKEN_INTEGER,
    TOKEN_FLOAT,
    TOKEN_STRING,
    TOKEN_CHAR,

    // Keywords
    TOKEN_KW_FUNC,
    TOKEN_KW_IKWID,
    TOKEN_KW_MUT,
    TOKEN_KW_IF,
    TOKEN_KW_ELSE,
    TOKEN_KW_RETURN,
    TOKEN_KW_TRUE,
    TOKEN_KW_FALSE,
    TOKEN_KW_WHILE,
    TOKEN_KW_BREAK,
    TOKEN_KW_CONTINUE,
    TOKEN_KW_FOR,
    TOKEN_KW_IN,
    TOKEN_KW_STRUCT,
    TOKEN_KW_IMPL,
    TOKEN_KW_ENUM,
    TOKEN_KW_MATCH,
    TOKEN_KW_DEFER,
    TOKEN_KW_IMPORT,
    TOKEN_KW_PUB,
    TOKEN_KW_EXTERN,

    // Types
    TOKEN_TYPE_INT,
    TOKEN_TYPE_UINT,
    TOKEN_TYPE_FLOAT,
    TOKEN_TYPE_STR,
    TOKEN_TYPE_BOOL,
    TOKEN_TYPE_CHAR,

    // Arithmetic operators
    TOKEN_PLUS,
    TOKEN_MINUS,
    TOKEN_STAR,
    TOKEN_SLASH,
    TOKEN_PERCENT,

    // bit operators, & is TOKEN_AMP and ! is TOKEN_BANG
    TOKEN_PIPE,
    TOKEN_CARET,
    TOKEN_LESS_LESS,
    TOKEN_GREATER_GREATER,

    // Comparison operators
    TOKEN_EQUAL,
    TOKEN_EQUAL_EQUAL,
    TOKEN_BANG_EQUAL,
    TOKEN_LESS,
    TOKEN_GREATER,
    TOKEN_LESS_EQUAL,
    TOKEN_GREATER_EQUAL,

    // Compound assignment
    TOKEN_PLUS_EQUAL,
    TOKEN_MINUS_EQUAL,
    TOKEN_STAR_EQUAL,
    TOKEN_SLASH_EQUAL,
    TOKEN_PERCENT_EQUAL,
    TOKEN_AMP_EQUAL,
    TOKEN_PIPE_EQUAL,
    TOKEN_CARET_EQUAL,
    TOKEN_LESS_LESS_EQUAL,
    TOKEN_GREATER_GREATER_EQUAL,

    // Logical operators
    TOKEN_AND_AND,
    // a single & takes a reference
    TOKEN_AMP,
    TOKEN_PIPE_PIPE,
    TOKEN_BANG,
    // x? hands a None or an Err straight back to the caller
    TOKEN_QUESTION,

    // Punctuation
    TOKEN_LEFT_BRACE,
    TOKEN_RIGHT_BRACE,
    TOKEN_LEFT_PAREN,
    TOKEN_RIGHT_PAREN,
    TOKEN_LEFT_BRACKET,
    TOKEN_RIGHT_BRACKET,
    TOKEN_COMMA,
    TOKEN_COLON,
    TOKEN_SEMICOLON,
    TOKEN_ARROW,
    TOKEN_FAT_ARROW,
    TOKEN_DOT,
    TOKEN_DOT_DOT,
    TOKEN_DOT_DOT_EQUAL

} TokenType;

typedef struct {
    TokenType type;

    const char *start;
    size_t length;

    uint32_t line;
    uint32_t column;
} Token;

const char *token_type_name(TokenType type);

#endif
