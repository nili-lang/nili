
#ifndef NILI_LEXER_H
#define NILI_LEXER_H

#include <stddef.h>
#include <stdint.h>

#include <nili/token.h>

typedef struct {
    const char *source;
    size_t position;

    uint32_t line;
    uint32_t column;
} Lexer;

void lexer_init(Lexer *lexer, const char *source);
Token lexer_next(Lexer *lexer);

#endif
