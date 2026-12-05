// mkstemps is not posix, glibc hides it without this
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nili/codegen.h>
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

// runs cc so we dont have to know where crt files and libc live
static int link_object(const char *object_path, const char *out_path) {
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        execlp("cc", "cc", object_path, "-o", out_path, (char *)NULL);
        perror("cc");
        _exit(127);
    }

    int status;
    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return 1;
    }

    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 1;
}

static int build(const IrModule *module, const char *out_path) {
    // a unique temp file so we never clobber someones own .o next to the output
    const char *tmp_dir = getenv("TMPDIR");
    if (!tmp_dir || !*tmp_dir)
        tmp_dir = "/tmp";

    size_t length = strlen(tmp_dir) + sizeof("/nili-XXXXXX.o");
    char *object_path = malloc(length);

    if (!object_path) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }

    snprintf(object_path, length, "%s/nili-XXXXXX.o", tmp_dir);
    int fd = mkstemps(object_path, 2);

    if (fd < 0) {
        perror(object_path);
        free(object_path);
        return 1;
    }
    close(fd);

    char error[256];
    int status = 0;

    if (!codegen_object(module, object_path, error, sizeof(error))) {
        fprintf(stderr, "error: %s\n", error);
        status = 1;
    } else {
        status = link_object(object_path, out_path);
    }

    remove(object_path);
    free(object_path);
    return status;
}

static int emit(const IrModule *module, char mode, const char *out_path) {
    char error[256];

    switch (mode) {
        case 'i':
            ir_module_print(stdout, module);
            return 0;

        case 'l':
            if (!codegen_print(stdout, module, error, sizeof(error))) {
                fprintf(stderr, "error: %s\n", error);
                return 1;
            }
            return 0;

        default:
            return build(module, out_path);
    }
}

// mode is the flag letter: p prints the ast, c only checks, i prints the ir,
// l prints llvm ir and b builds out_path
static int run_frontend(const char *path, char mode, const char *out_path) {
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

    if (mode != 'c') {
        IrModule *module = ir_lower(program);

        if (module) {
            status = emit(module, mode, out_path);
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

    if (argc == 3 && (strcmp(argv[1], "-p") == 0 || strcmp(argv[1], "-c") == 0 ||
                      strcmp(argv[1], "-i") == 0 || strcmp(argv[1], "-l") == 0))
        return run_frontend(argv[2], argv[1][1], NULL);

    if (argc == 5 && strcmp(argv[1], "build") == 0 && strcmp(argv[3], "-o") == 0)
        return run_frontend(argv[2], 'b', argv[4]);

    fprintf(stderr, "usage: nili -t|-p|-c|-i|-l <file>\n       nili build <file> -o <out>\n");
    return 1;
}
