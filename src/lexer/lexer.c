
#include <nili/lexer.h>

#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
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
    {"for", TOKEN_KW_FOR},
    {"in", TOKEN_KW_IN},
    {"struct", TOKEN_KW_STRUCT},
    {"impl", TOKEN_KW_IMPL},
    {"enum", TOKEN_KW_ENUM},
    {"match", TOKEN_KW_MATCH},
    {"defer", TOKEN_KW_DEFER},
    {"import", TOKEN_KW_IMPORT},
    {"pub", TOKEN_KW_PUB},
    {"extern", TOKEN_KW_EXTERN},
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

static int digit_value(char c) {
    if (isdigit((unsigned char)c))
        return c - '0';
    if (isxdigit((unsigned char)c))
        return tolower((unsigned char)c) - 'a' + 10;
    return 99;
}

// reads digits of the base with single underscores between them, false if there were none
static bool scan_digits(Lexer *lexer, int base) {
    if (digit_value(peek(lexer)) >= base)
        return false;

    while (digit_value(peek(lexer)) < base ||
           (peek(lexer) == '_' && digit_value(lexer->source[lexer->position + 1]) < base))
        advance(lexer);

    return true;
}

static Token scan_number(Lexer *lexer) {
    size_t start_pos = lexer->position;
    uint32_t line = lexer->line;
    uint32_t column = lexer->column;
    TokenType type = TOKEN_INTEGER;
    bool ok = true;

    char prefix = lexer->source[lexer->position + 1];
    if (peek(lexer) == '0' && (prefix == 'x' || prefix == 'b' || prefix == 'o')) {
        advance(lexer);
        advance(lexer);
        ok = scan_digits(lexer, prefix == 'x' ? 16 : prefix == 'b' ? 2 : 8);
    } else {
        scan_digits(lexer, 10);

        if (peek(lexer) == '.' && isdigit((unsigned char)lexer->source[lexer->position + 1])) {
            advance(lexer);
            scan_digits(lexer, 10);
            type = TOKEN_FLOAT;
        }

        if (peek(lexer) == 'e' || peek(lexer) == 'E') {
            advance(lexer);
            if (peek(lexer) == '+' || peek(lexer) == '-')
                advance(lexer);
            ok = scan_digits(lexer, 10);
            type = TOKEN_FLOAT;
        }
    }

    // things like 12abc or 1__0 are one bad token, not a number and a name
    while (isalnum((unsigned char)peek(lexer)) || peek(lexer) == '_') {
        advance(lexer);
        ok = false;
    }

    const char *start = lexer->source + start_pos;
    size_t length = lexer->position - start_pos;

    if (!ok)
        return error_token(lexer, start, length, line, column);

    return make_token(lexer, type, start, length, line, column);
}

bool lexer_int_value(Token token, uint64_t *out) {
    int base = 10;
    size_t i = 0;

    if (token.length > 2 && token.start[0] == '0' && isalpha((unsigned char)token.start[1])) {
        base = token.start[1] == 'x' ? 16 : token.start[1] == 'b' ? 2 : 8;
        i = 2;
    }

    uint64_t value = 0;
    for (; i < token.length; i++) {
        if (token.start[i] == '_')
            continue;

        uint64_t digit = (uint64_t)digit_value(token.start[i]);
        if (value > (UINT64_MAX - digit) / (uint64_t)base)
            return false;
        value = value * (uint64_t)base + digit;
    }

    *out = value;
    return true;
}

double lexer_float_value(Token token) {
    char text[512];
    size_t length = 0;

    // shortcut: float literals past 511 chars get cut, nobody writes those
    for (size_t i = 0; i < token.length && length < sizeof(text) - 1; i++) {
        if (token.start[i] != '_')
            text[length++] = token.start[i];
    }

    text[length] = '\0';
    return strtod(text, NULL);
}

static bool is_scalar(uint32_t value) {
    return value <= 0x10FFFF && (value < 0xD800 || value > 0xDFFF);
}

static size_t decode_escape(const char *text, size_t length, uint32_t *out) {
    if (length < 2)
        return 0;

    switch (text[1]) {
        case 'n': *out = '\n'; return 2;
        case 't': *out = '\t'; return 2;
        case 'r': *out = '\r'; return 2;
        case '0': *out = '\0'; return 2;
        case '\'': *out = '\''; return 2;
        case '"': *out = '"'; return 2;
        case '\\': *out = '\\'; return 2;
        case 'u': break;
        default: return 0;
    }

    // \u{1f600} takes one to six hex digits
    if (length < 4 || text[2] != '{')
        return 0;

    uint32_t value = 0;
    size_t i = 3;
    for (; i < length && text[i] != '}'; i++) {
        if (!isxdigit((unsigned char)text[i]) || i - 3 >= 6)
            return 0;
        value = value * 16 + (uint32_t)(isdigit((unsigned char)text[i]) ? text[i] - '0' : (tolower((unsigned char)text[i]) - 'a' + 10));
    }

    if (i >= length || i == 3 || !is_scalar(value))
        return 0;

    *out = value;
    return i + 1;
}

size_t lexer_decode_char(const char *text, size_t length, uint32_t *out) {
    if (length == 0)
        return 0;

    if (text[0] == '\\')
        return decode_escape(text, length, out);

    unsigned char lead = (unsigned char)text[0];
    size_t size;
    uint32_t value;
    uint32_t min;

    if (lead < 0x80) {
        *out = lead;
        return 1;
    } else if ((lead & 0xE0) == 0xC0) {
        size = 2; value = lead & 0x1F; min = 0x80;
    } else if ((lead & 0xF0) == 0xE0) {
        size = 3; value = lead & 0x0F; min = 0x800;
    } else if ((lead & 0xF8) == 0xF0) {
        size = 4; value = lead & 0x07; min = 0x10000;
    } else {
        return 0;
    }

    if (length < size)
        return 0;

    for (size_t i = 1; i < size; i++) {
        unsigned char next = (unsigned char)text[i];
        if ((next & 0xC0) != 0x80)
            return 0;
        value = (value << 6) | (next & 0x3F);
    }

    // overlong forms would let one char have two spellings
    if (value < min || !is_scalar(value))
        return 0;

    *out = value;
    return size;
}

static bool valid_literal_body(const char *text, size_t length, size_t *char_count) {
    size_t count = 0;

    for (size_t i = 0; i < length; count++) {
        uint32_t value;
        size_t used = lexer_decode_char(text + i, length - i, &value);
        if (used == 0)
            return false;
        i += used;
    }

    *char_count = count;
    return true;
}

static Token scan_char(Lexer *lexer) {
    size_t start_pos = lexer->position;
    uint32_t line = lexer->line;
    uint32_t column = lexer->column;

    advance(lexer);

    while (peek(lexer) != '\'' && peek(lexer) != '\n' && peek(lexer) != '\0') {
        if (peek(lexer) == '\\' && lexer->source[lexer->position + 1] != '\0')
            advance(lexer);
        advance(lexer);
    }

    bool closed = match(lexer, '\'');
    const char *start = lexer->source + start_pos;
    size_t length = lexer->position - start_pos;
    size_t char_count = 0;

    if (!closed || !valid_literal_body(start + 1, length - 2, &char_count) || char_count != 1)
        return error_token(lexer, start, length, line, column);

    return make_token(lexer, TOKEN_CHAR, start, length, line, column);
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

    const char *start = lexer->source + start_pos;
    size_t length = lexer->position - start_pos;
    size_t char_count;

    if (!valid_literal_body(start + 1, length - 2, &char_count))
        return error_token(lexer, start, length, line, column);

    return make_token(lexer, TOKEN_STRING, start, length, line, column);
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

    if (c == '\'') {
        lexer->position--;
        lexer->column--;
        return scan_char(lexer);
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
                match(lexer, '=') ? TOKEN_EQUAL_EQUAL : match(lexer, '>') ? TOKEN_FAT_ARROW : TOKEN_EQUAL,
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
            return make_token(lexer,
                match(lexer, '&') ? TOKEN_AND_AND : match(lexer, '=') ? TOKEN_AMP_EQUAL : TOKEN_AMP,
                lexer->source + start_pos,
                lexer->position - start_pos,
                line, column);

        case '|':
            return make_token(lexer,
                match(lexer, '|') ? TOKEN_PIPE_PIPE : match(lexer, '=') ? TOKEN_PIPE_EQUAL : TOKEN_PIPE,
                lexer->source + start_pos,
                lexer->position - start_pos,
                line, column);

        case '^':
            return make_token(lexer,
                match(lexer, '=') ? TOKEN_CARET_EQUAL : TOKEN_CARET,
                lexer->source + start_pos,
                lexer->position - start_pos,
                line, column);

        case '<':
            if (match(lexer, '<'))
                return make_token(lexer,
                    match(lexer, '=') ? TOKEN_LESS_LESS_EQUAL : TOKEN_LESS_LESS,
                    lexer->source + start_pos,
                    lexer->position - start_pos,
                    line, column);
            return make_token(lexer,
                match(lexer, '=') ? TOKEN_LESS_EQUAL : TOKEN_LESS,
                lexer->source + start_pos,
                lexer->position - start_pos,
                line, column);

        case '>':
            if (match(lexer, '>'))
                return make_token(lexer,
                    match(lexer, '=') ? TOKEN_GREATER_GREATER_EQUAL : TOKEN_GREATER_GREATER,
                    lexer->source + start_pos,
                    lexer->position - start_pos,
                    line, column);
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

        case '[':
            return make_token(lexer, TOKEN_LEFT_BRACKET,
                lexer->source + start_pos, 1, line, column);

        case ']':
            return make_token(lexer, TOKEN_RIGHT_BRACKET,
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

        case '?':
            return make_token(lexer, TOKEN_QUESTION,
                lexer->source + start_pos, 1, line, column);

        case '.':
            if (match(lexer, '.')) {
                if (match(lexer, '='))
                    return make_token(lexer, TOKEN_DOT_DOT_EQUAL,
                        lexer->source + start_pos, 3, line, column);
                return make_token(lexer, TOKEN_DOT_DOT,
                    lexer->source + start_pos, 2, line, column);
            }
            return make_token(lexer, TOKEN_DOT,
                lexer->source + start_pos, 1, line, column);
    }

    // a stray non ascii char is one bad token, not a broken piece of it
    unsigned char lead = (unsigned char)c;
    size_t size = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    for (size_t i = 1; i < size && ((unsigned char)peek(lexer) & 0xC0) == 0x80; i++)
        advance(lexer);

    return error_token(
        lexer, lexer->source + start_pos, lexer->position - start_pos, line, column
    );
}
