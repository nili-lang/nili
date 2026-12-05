#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <nili/lexer.h>

static void expect_token(
    Lexer *lexer,
    TokenType type,
    const char *text,
    uint32_t line,
    uint32_t column
) {
    Token token = lexer_next(lexer);
    assert(token.type == type);
    assert(token.line == line);
    assert(token.column == column);
    assert(token.length == strlen(text));
    assert(memcmp(token.start, text, token.length) == 0);
}

static void test_basic_declarations(void) {
    const char *source =
        "name = \"Tuna\";\n"
        "mut money = 123;\n"
        "ikwid func print() {}\n";

    Lexer lexer;
    lexer_init(&lexer, source);

    expect_token(&lexer, TOKEN_IDENTIFIER, "name", 1, 1);
    expect_token(&lexer, TOKEN_EQUAL, "=", 1, 6);
    expect_token(&lexer, TOKEN_STRING, "\"Tuna\"", 1, 8);
    expect_token(&lexer, TOKEN_SEMICOLON, ";", 1, 14);

    expect_token(&lexer, TOKEN_KW_MUT, "mut", 2, 1);
    expect_token(&lexer, TOKEN_IDENTIFIER, "money", 2, 5);
    expect_token(&lexer, TOKEN_EQUAL, "=", 2, 11);
    expect_token(&lexer, TOKEN_INTEGER, "123", 2, 13);
    expect_token(&lexer, TOKEN_SEMICOLON, ";", 2, 16);

    expect_token(&lexer, TOKEN_KW_IKWID, "ikwid", 3, 1);
    expect_token(&lexer, TOKEN_KW_FUNC, "func", 3, 7);
    expect_token(&lexer, TOKEN_IDENTIFIER, "print", 3, 12);
    expect_token(&lexer, TOKEN_LEFT_PAREN, "(", 3, 17);
    expect_token(&lexer, TOKEN_RIGHT_PAREN, ")", 3, 18);
    expect_token(&lexer, TOKEN_LEFT_BRACE, "{", 3, 20);
    expect_token(&lexer, TOKEN_RIGHT_BRACE, "}", 3, 21);
    expect_token(&lexer, TOKEN_EOF, "", 4, 1);
}

static void test_keywords_and_types(void) {
    const char *source =
        "func ikwid mut if else return true false "
        "int uint float str bool char";

    Lexer lexer;
    lexer_init(&lexer, source);

    expect_token(&lexer, TOKEN_KW_FUNC, "func", 1, 1);
    expect_token(&lexer, TOKEN_KW_IKWID, "ikwid", 1, 6);
    expect_token(&lexer, TOKEN_KW_MUT, "mut", 1, 12);
    expect_token(&lexer, TOKEN_KW_IF, "if", 1, 16);
    expect_token(&lexer, TOKEN_KW_ELSE, "else", 1, 19);
    expect_token(&lexer, TOKEN_KW_RETURN, "return", 1, 24);
    expect_token(&lexer, TOKEN_KW_TRUE, "true", 1, 31);
    expect_token(&lexer, TOKEN_KW_FALSE, "false", 1, 36);
    expect_token(&lexer, TOKEN_TYPE_INT, "int", 1, 42);
    expect_token(&lexer, TOKEN_TYPE_UINT, "uint", 1, 46);
    expect_token(&lexer, TOKEN_TYPE_FLOAT, "float", 1, 51);
    expect_token(&lexer, TOKEN_TYPE_STR, "str", 1, 57);
    expect_token(&lexer, TOKEN_TYPE_BOOL, "bool", 1, 61);
    expect_token(&lexer, TOKEN_TYPE_CHAR, "char", 1, 66);
    expect_token(&lexer, TOKEN_EOF, "", 1, 70);
}

static void test_loop_keywords(void) {
    Lexer lexer;
    lexer_init(&lexer, "while break continue whiles");

    expect_token(&lexer, TOKEN_KW_WHILE, "while", 1, 1);
    expect_token(&lexer, TOKEN_KW_BREAK, "break", 1, 7);
    expect_token(&lexer, TOKEN_KW_CONTINUE, "continue", 1, 13);
    expect_token(&lexer, TOKEN_IDENTIFIER, "whiles", 1, 22);
    expect_token(&lexer, TOKEN_EOF, "", 1, 28);
}

static void test_logical_operators(void) {
    Lexer lexer;
    lexer_init(&lexer, "a && !b || c != d");

    expect_token(&lexer, TOKEN_IDENTIFIER, "a", 1, 1);
    expect_token(&lexer, TOKEN_AND_AND, "&&", 1, 3);
    expect_token(&lexer, TOKEN_BANG, "!", 1, 6);
    expect_token(&lexer, TOKEN_IDENTIFIER, "b", 1, 7);
    expect_token(&lexer, TOKEN_PIPE_PIPE, "||", 1, 9);
    expect_token(&lexer, TOKEN_IDENTIFIER, "c", 1, 12);
    expect_token(&lexer, TOKEN_BANG_EQUAL, "!=", 1, 14);
    expect_token(&lexer, TOKEN_IDENTIFIER, "d", 1, 17);

    Lexer single;
    lexer_init(&single, "a & b");
    expect_token(&single, TOKEN_IDENTIFIER, "a", 1, 1);
    expect_token(&single, TOKEN_ERROR, "&", 1, 3);

    lexer_init(&single, "|");
    expect_token(&single, TOKEN_ERROR, "|", 1, 1);
}

static void test_compound_assignment(void) {
    Lexer lexer;
    lexer_init(&lexer, "+= -= *= /= %= -> - / // gone\n+");

    expect_token(&lexer, TOKEN_PLUS_EQUAL, "+=", 1, 1);
    expect_token(&lexer, TOKEN_MINUS_EQUAL, "-=", 1, 4);
    expect_token(&lexer, TOKEN_STAR_EQUAL, "*=", 1, 7);
    expect_token(&lexer, TOKEN_SLASH_EQUAL, "/=", 1, 10);
    expect_token(&lexer, TOKEN_PERCENT_EQUAL, "%=", 1, 13);
    expect_token(&lexer, TOKEN_ARROW, "->", 1, 16);
    expect_token(&lexer, TOKEN_MINUS, "-", 1, 19);
    expect_token(&lexer, TOKEN_SLASH, "/", 1, 21);
    expect_token(&lexer, TOKEN_PLUS, "+", 2, 1);
}

static void test_operators_numbers_and_comments(void) {
    const char *source =
        "x = 3.14 + 2 - 1 * 4 / 2 % 3; // math\n"
        "a == b != c < d <= e > f >= g -> int : ,";

    Lexer lexer;
    lexer_init(&lexer, source);

    expect_token(&lexer, TOKEN_IDENTIFIER, "x", 1, 1);
    expect_token(&lexer, TOKEN_EQUAL, "=", 1, 3);
    expect_token(&lexer, TOKEN_FLOAT, "3.14", 1, 5);
    expect_token(&lexer, TOKEN_PLUS, "+", 1, 10);
    expect_token(&lexer, TOKEN_INTEGER, "2", 1, 12);
    expect_token(&lexer, TOKEN_MINUS, "-", 1, 14);
    expect_token(&lexer, TOKEN_INTEGER, "1", 1, 16);
    expect_token(&lexer, TOKEN_STAR, "*", 1, 18);
    expect_token(&lexer, TOKEN_INTEGER, "4", 1, 20);
    expect_token(&lexer, TOKEN_SLASH, "/", 1, 22);
    expect_token(&lexer, TOKEN_INTEGER, "2", 1, 24);
    expect_token(&lexer, TOKEN_PERCENT, "%", 1, 26);
    expect_token(&lexer, TOKEN_INTEGER, "3", 1, 28);
    expect_token(&lexer, TOKEN_SEMICOLON, ";", 1, 29);

    expect_token(&lexer, TOKEN_IDENTIFIER, "a", 2, 1);
    expect_token(&lexer, TOKEN_EQUAL_EQUAL, "==", 2, 3);
    expect_token(&lexer, TOKEN_IDENTIFIER, "b", 2, 6);
    expect_token(&lexer, TOKEN_BANG_EQUAL, "!=", 2, 8);
    expect_token(&lexer, TOKEN_IDENTIFIER, "c", 2, 11);
    expect_token(&lexer, TOKEN_LESS, "<", 2, 13);
    expect_token(&lexer, TOKEN_IDENTIFIER, "d", 2, 15);
    expect_token(&lexer, TOKEN_LESS_EQUAL, "<=", 2, 17);
    expect_token(&lexer, TOKEN_IDENTIFIER, "e", 2, 20);
    expect_token(&lexer, TOKEN_GREATER, ">", 2, 22);
    expect_token(&lexer, TOKEN_IDENTIFIER, "f", 2, 24);
    expect_token(&lexer, TOKEN_GREATER_EQUAL, ">=", 2, 26);
    expect_token(&lexer, TOKEN_IDENTIFIER, "g", 2, 29);
    expect_token(&lexer, TOKEN_ARROW, "->", 2, 31);
    expect_token(&lexer, TOKEN_TYPE_INT, "int", 2, 34);
    expect_token(&lexer, TOKEN_COLON, ":", 2, 38);
    expect_token(&lexer, TOKEN_COMMA, ",", 2, 40);
    expect_token(&lexer, TOKEN_EOF, "", 2, 41);
}

static void test_strings_and_errors(void) {
    Lexer escaped;
    lexer_init(&escaped, "\"hi \\\"tuna\\\"\"");
    expect_token(&escaped, TOKEN_STRING, "\"hi \\\"tuna\\\"\"", 1, 1);
    expect_token(&escaped, TOKEN_EOF, "", 1, 14);

    Lexer unterminated;
    lexer_init(&unterminated, "\"oops");
    expect_token(&unterminated, TOKEN_ERROR, "\"oops", 1, 1);

    Lexer bad_char;
    lexer_init(&bad_char, "@");
    expect_token(&bad_char, TOKEN_ERROR, "@", 1, 1);
}

int main(void) {
    test_basic_declarations();
    test_keywords_and_types();
    test_loop_keywords();
    test_logical_operators();
    test_compound_assignment();
    test_operators_numbers_and_comments();
    test_strings_and_errors();

    printf("lexer tests passed\n");
    return 0;
}
