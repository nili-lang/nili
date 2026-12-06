#ifndef NILI_PARSER_H
#define NILI_PARSER_H

#include <stdbool.h>
#include <stdint.h>

#include <nili/ast.h>
#include <nili/lexer.h>

typedef struct {
    Lexer *lexer;
    Token current;
    Token next;
    Token previous;

    // set while parsing an if, while or for header, where `name {` opens the body
    bool no_struct_literal;

    bool had_error;
    uint32_t error_line;
    uint32_t error_column;
    char error_message[128];
} Parser;

void parser_init(Parser *parser, Lexer *lexer);
AstProgram *parser_parse(Parser *parser);

#endif
