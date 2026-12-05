#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <nili/ir.h>
#include <nili/lexer.h>
#include <nili/parser.h>
#include <nili/sema.h>

static char *read_file(const char *path) {
    FILE *file = fopen(path, "rb");

    if (!file) {
        perror(path);
        return NULL;
    }

    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);

    if (size < 0) {
        fclose(file);
        return NULL;
    }

    char *source = malloc((size_t)size + 1);

    if (!source) {
        fclose(file);
        return NULL;
    }

    size_t read = fread(source, 1, (size_t)size, file);
    source[read] = '\0';

    fclose(file);
    return source;
}

static int tokenize(const char *path) {
    char *source = read_file(path);

    if (!source)
        return 1;

    Lexer lexer;
    lexer_init(&lexer, source);

    for (;;) {
        Token token = lexer_next(&lexer);

        printf(
            "%u:%u %-16s %.*s\n",
            token.line,
            token.column,
            token_type_name(token.type),
            (int)token.length,
            token.start
        );

        if (token.type == TOKEN_ERROR) {
            free(source);
            return 1;
        }

        if (token.type == TOKEN_EOF)
            break;
    }

    free(source);
    return 0;
}

// mode is the flag letter: p prints the ast, c only checks, i prints the ir
static int run_frontend(const char *path, char mode) {
    char *source = read_file(path);

    if (!source)
        return 1;

    Lexer lexer;
    lexer_init(&lexer, source);

    Parser parser;
    parser_init(&parser, &lexer);

    AstProgram *program = parser_parse(&parser);

    if (!program) {
        fprintf(
            stderr,
            "%s:%u:%u: %s\n",
            path,
            parser.error_line,
            parser.error_column,
            parser.error_message
        );
        free(source);
        return 1;
    }

    if (mode == 'p') {
        ast_program_print(stdout, program);
        ast_program_free(program);
        free(source);
        return 0;
    }

    Sema sema;

    if (!sema_check(&sema, program)) {
        fprintf(
            stderr,
            "%s:%u:%u: %s\n",
            path,
            sema.error_line,
            sema.error_column,
            sema.error_message
        );
        ast_program_free(program);
        free(source);
        return 1;
    }

    int status = 0;

    if (mode == 'i') {
        IrModule *module = ir_lower(program);

        if (module) {
            ir_module_print(stdout, module);
            ir_module_free(module);
        } else {
            fprintf(stderr, "%s: out of memory\n", path);
            status = 1;
        }
    }

    ast_program_free(program);
    free(source);
    return status;
}

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "-t") == 0)
        return tokenize(argv[2]);

    if (argc == 3 && (strcmp(argv[1], "-p") == 0 || strcmp(argv[1], "-c") == 0 || strcmp(argv[1], "-i") == 0))
        return run_frontend(argv[2], argv[1][1]);

    fprintf(stderr, "usage: nili -t|-p|-c|-i <file>\n");
    return 1;
}
