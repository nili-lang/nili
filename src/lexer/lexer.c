
#include <nili/lexer.h>

#include <ctype.h>
#include <string.h>

static char peek(Lexer *lexer) {
    return lexer->source[lexer->position];
}

static char advance(Lexer *lexer) {
    char c = lexer->source[lexer->position++];

    if (c == '\n') {
        lexer->line++;
        lexer->column = 1;
    } else {
        lexer->column++;
    }

    return c;
}

static int match(Lexer *lexer, char expected) {
    if (peek(lexer) != expected)
        return 0;

    advance(lexer);
    return 1;
}

static Token make_token(
    Lexer *lexer,
    TokenType type,
    const char *start,
    size_t length,
    uint32_t line,
    uint32_t column
) {
    (void)lexer;

    return (Token) {
        .type = type,
        .start = start,
        .length = length,
        .line = line,
        .column = column
    };
}

static Token error_token(
    Lexer *lexer,
    const char *start,
    size_t length,
    uint32_t line,
    uint32_t column
) {
    return make_token(
        lexer,
        TOKEN_ERROR,
        start,
        length,
        line,
        column
    );
}

void lexer_init(Lexer *lexer, const char *source) {
    lexer->source = source;
    lexer->position = 0;
    lexer->line = 1;
    lexer->column = 1;
}

static const struct {
    const char *text;
    TokenType type;
} keywords[] = {
    {"func", TOKEN_KW_FUNC},
    {"ikwid", TOKEN_KW_IKWID},
    {"mut", TOKEN_KW_MUT},
    {"if", TOKEN_KW_IF},
    {"else", TOKEN_KW_ELSE},
    {"return", TOKEN_KW_RETURN},
    {"true", TOKEN_KW_TRUE},
    {"false", TOKEN_KW_FALSE},
    {"while", TOKEN_KW_WHILE},
    {"break", TOKEN_KW_BREAK},
    {"continue", TOKEN_KW_CONTINUE},
    {"int", TOKEN_TYPE_INT},
    {"uint", TOKEN_TYPE_UINT},
    {"float", TOKEN_TYPE_FLOAT},
    {"str", TOKEN_TYPE_STR},
    {"bool", TOKEN_TYPE_BOOL},
    {"char", TOKEN_TYPE_CHAR},
};

static Token scan_identifier(Lexer *lexer) {
    size_t start_pos = lexer->position;
    uint32_t line = lexer->line;
    uint32_t column = lexer->column;

    while (isalnum((unsigned char)peek(lexer)) || peek(lexer) == '_')
        advance(lexer);

    const char *start = lexer->source + start_pos;
    size_t length = lexer->position - start_pos;

    TokenType type = TOKEN_IDENTIFIER;

    for (size_t i = 0; i < sizeof(keywords) / sizeof(keywords[0]); i++) {
        if (strlen(keywords[i].text) == length && memcmp(start, keywords[i].text, length) == 0) {
            type = keywords[i].type;
            break;
        }
    }

    return make_token(
        lexer, type, start, length, line, column
    );
}

static Token scan_number(Lexer *lexer) {
    size_t start_pos = lexer->position;
    uint32_t line = lexer->line;
    uint32_t column = lexer->column;

    while (isdigit((unsigned char)peek(lexer)))
        advance(lexer);

    TokenType type = TOKEN_INTEGER;

    if (peek(lexer) == '.' &&
        isdigit((unsigned char)lexer->source[lexer->position + 1])) {
        advance(lexer);

        while (isdigit((unsigned char)peek(lexer)))
            advance(lexer);

        type = TOKEN_FLOAT;
    }

    const char *start = lexer->source + start_pos;
    size_t length = lexer->position - start_pos;

    return make_token(
        lexer, type, start, length, line, column
    );
}

static Token scan_string(Lexer *lexer) {
    size_t start_pos = lexer->position;
    uint32_t line = lexer->line;
    uint32_t column = lexer->column;

    advance(lexer);

    while (peek(lexer) != '"' && peek(lexer) != '\0') {
        if (peek(lexer) == '\\') {
            advance(lexer);

            if (peek(lexer) == '\0')
                break;
        }

        advance(lexer);
    }

    if (peek(lexer) == '\0') {
        return error_token(
            lexer,
            lexer->source + start_pos,
            lexer->position - start_pos,
            line,
            column
        );
    }

    advance(lexer);

    return make_token(
        lexer,
        TOKEN_STRING,
        lexer->source + start_pos,
        lexer->position - start_pos,
        line,
        column
    );
}

Token lexer_next(Lexer *lexer) {
    while (peek(lexer) != '\0') {
        char c = peek(lexer);

        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance(lexer);
            continue;
        }

        break;
    }

    size_t start_pos = lexer->position;
    uint32_t line = lexer->line;
    uint32_t column = lexer->column;

    if (peek(lexer) == '\0') {
        return make_token(
            lexer,
            TOKEN_EOF,
            lexer->source + lexer->position,
            0,
            lexer->line,
            lexer->column
        );
    }

    char c = advance(lexer);

    if (isalpha((unsigned char)c) || c == '_') {
        lexer->position--;
        lexer->column--;
        return scan_identifier(lexer);
    }

    if (isdigit((unsigned char)c)) {
        lexer->position--;
        lexer->column--;
        return scan_number(lexer);
    }

    if (c == '"') {
        lexer->position--;
        lexer->column--;
        return scan_string(lexer);
    }

    switch (c) {
        case '+':
            if (match(lexer, '='))
                return make_token(lexer, TOKEN_PLUS_EQUAL,
                    lexer->source + start_pos, 2, line, column);

            return make_token(lexer, TOKEN_PLUS,
                lexer->source + start_pos, 1, line, column);

        case '-':
            if (match(lexer, '>'))
                return make_token(lexer, TOKEN_ARROW,
                    lexer->source + start_pos, 2, line, column);

            if (match(lexer, '='))
                return make_token(lexer, TOKEN_MINUS_EQUAL,
                    lexer->source + start_pos, 2, line, column);

            return make_token(lexer, TOKEN_MINUS,
                lexer->source + start_pos, 1, line, column);

        case '*':
            if (match(lexer, '='))
                return make_token(lexer, TOKEN_STAR_EQUAL,
                    lexer->source + start_pos, 2, line, column);

            return make_token(lexer, TOKEN_STAR,
                lexer->source + start_pos, 1, line, column);

        case '/':
            if (match(lexer, '/')) {
                while (peek(lexer) != '\n' && peek(lexer) != '\0')
                    advance(lexer);

                return lexer_next(lexer);
            }

            if (match(lexer, '='))
                return make_token(lexer, TOKEN_SLASH_EQUAL,
                    lexer->source + start_pos, 2, line, column);

            return make_token(lexer, TOKEN_SLASH,
                lexer->source + start_pos, 1, line, column);

        case '%':
            if (match(lexer, '='))
                return make_token(lexer, TOKEN_PERCENT_EQUAL,
                    lexer->source + start_pos, 2, line, column);

            return make_token(lexer, TOKEN_PERCENT,
                lexer->source + start_pos, 1, line, column);

        case '=':
            return make_token(lexer,
                match(lexer, '=') ? TOKEN_EQUAL_EQUAL : TOKEN_EQUAL,
                lexer->source + start_pos,
                lexer->position - start_pos,
                line, column);

        case '!':
            if (match(lexer, '=')) {
                return make_token(lexer, TOKEN_BANG_EQUAL,
                    lexer->source + start_pos, 2, line, column);
            }
            return make_token(lexer, TOKEN_BANG,
                lexer->source + start_pos, 1, line, column);

        case '&':
            if (match(lexer, '&'))
                return make_token(lexer, TOKEN_AND_AND,
                    lexer->source + start_pos, 2, line, column);
            break;

        case '|':
            if (match(lexer, '|'))
                return make_token(lexer, TOKEN_PIPE_PIPE,
                    lexer->source + start_pos, 2, line, column);
            break;

        case '<':
            return make_token(lexer,
                match(lexer, '=') ? TOKEN_LESS_EQUAL : TOKEN_LESS,
                lexer->source + start_pos,
                lexer->position - start_pos,
                line, column);

        case '>':
            return make_token(lexer,
                match(lexer, '=') ? TOKEN_GREATER_EQUAL : TOKEN_GREATER,
                lexer->source + start_pos,
                lexer->position - start_pos,
                line, column);

        case '{':
            return make_token(lexer, TOKEN_LEFT_BRACE,
                lexer->source + start_pos, 1, line, column);

        case '}':
            return make_token(lexer, TOKEN_RIGHT_BRACE,
                lexer->source + start_pos, 1, line, column);

        case '(':
            return make_token(lexer, TOKEN_LEFT_PAREN,
                lexer->source + start_pos, 1, line, column);

        case ')':
            return make_token(lexer, TOKEN_RIGHT_PAREN,
                lexer->source + start_pos, 1, line, column);

        case ',':
            return make_token(lexer, TOKEN_COMMA,
                lexer->source + start_pos, 1, line, column);

        case ':':
            return make_token(lexer, TOKEN_COLON,
                lexer->source + start_pos, 1, line, column);

        case ';':
            return make_token(lexer, TOKEN_SEMICOLON,
                lexer->source + start_pos, 1, line, column);
    }

    return error_token(
        lexer, lexer->source + start_pos, 1, line, column
    );
}
