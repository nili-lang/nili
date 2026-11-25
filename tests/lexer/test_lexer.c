
#include <stdio.h>
#include <nili/lexer.h>

int main(void) {
    const char *source =
        "name = \"Tuna\"\n"
        "mut money = 123\n"
        "ikwid func print() {}\n";

    Lexer lexer;
    lexer_init(&lexer, source);

    Token token;

    do {
        token = lexer_next(&lexer);

        printf(
            "%u:%u %-16s %.*s\n",
            token.line,
            token.column,
            token_type_name(token.type),
            (int)token.length,
            token.start
        );

        if (token.type == TOKEN_ERROR)
            return 1;

    } while (token.type != TOKEN_EOF);

    return 0;
}
