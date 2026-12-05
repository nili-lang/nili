
#ifndef NILI_LEXER_H
#define NILI_LEXER_H

#include <stdbool.h>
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

// decodes one char of a string or char literal body, either an escape or one utf-8 char.
// returns how many bytes it used, or 0 when the text there is not valid
size_t lexer_decode_char(const char *text, size_t length, uint32_t *out);

// value of an integer token in any base, false when it does not fit in 64 bits
bool lexer_int_value(Token token, uint64_t *out);

// value of a float token, underscores are skipped
double lexer_float_value(Token token);

#endif
