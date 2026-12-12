
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <nili/codegen.h>
#include <nili/ir.h>
#include <nili/lexer.h>
#include <nili/parser.h>
#include <nili/platform.h>
#include <nili/sema.h>

static char *read_file(const char *path) {
    FILE *file = fopen(path, "rb");

    // the same words the runtime uses, so both compilers and nili programs say it alike
    if (!file) {
        fprintf(stderr, "cannot open %s: %s\n", path, strerror(errno));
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

static const char runtime_source[] =
#include "runtime.inc"
    ;

// the runtime of a freestanding build, in nili, loaded like one more file
static const char core_source[] =
#include "core.inc"
    ;
static const char core_path[] = "<runtime core>";

// the -l flags after build, cc gets them as they are
static char **link_flags;
static int link_flag_count;
// build --freestanding writes the object itself and links nothing
static bool freestanding;
// --target after --freestanding, NULL for this machine's cpu
static const char *target_arch;


// windows has no strndup
static char *copy_text(const char *text, size_t length) {
    char *copy = malloc(length + 1);
    if (copy) {
        memcpy(copy, text, length);
        copy[length] = '\0';
    }
    return copy;
}

// links the object and the runtime, which is compiled right there. the -l flags come last
static int link_object(const char *object_path, const char *runtime_path, const char *out_path) {
    size_t fixed = 0;
    const char *const *link_command = platform_link_command(&fixed);
    const char **argv = calloc(fixed + 4 + (size_t)link_flag_count + 1, sizeof(char *));
    if (!argv) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    size_t length = strlen(out_path);
    size_t suffix = strlen(platform_exe_suffix());
    bool has_suffix = length >= suffix && strcmp(out_path + length - suffix, platform_exe_suffix()) == 0;
    char *program = malloc(length + suffix + 1);
    if (!program) {
        free(argv);
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    snprintf(program, length + suffix + 1, "%s%s", out_path, has_suffix ? "" : platform_exe_suffix());

    memcpy(argv, link_command, fixed * sizeof(char *));
    size_t count = fixed;
    argv[count++] = object_path;
    argv[count++] = runtime_path;
    argv[count++] = "-o";
    argv[count++] = program;
    for (int i = 0; i < link_flag_count; i++)
        argv[count++] = link_flags[i];
    int status = platform_run(argv);
    free(argv);
    free(program);
    return status;
}

// a unique temp file so we never clobber someones own files next to the output
static char *temp_file(const char *suffix) {
    const char *dir = platform_temp_dir();
    size_t length = strlen(dir) + strlen("/nili-XXXXXXXX") + strlen(suffix) + 1;
    char *path = malloc(length);
    if (!path) {
        fprintf(stderr, "out of memory\n");
        return NULL;
    }
    FILE *file = platform_create_new(path, length, dir, suffix);
    if (!file) {
        perror(path);
        free(path);
        return NULL;
    }
    fclose(file);
    return path;
}

static bool write_file(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    if (!file) {
        perror(path);
        return false;
    }

    bool ok = fputs(text, file) >= 0;
    ok = fclose(file) == 0 && ok;
    if (!ok)
        perror(path);
    return ok;
}

static int build(const IrModule *module, const char *out_path, CodegenError *error) {
    char *object_path = temp_file(".o");
    char *runtime_path = temp_file(".c");
    int status = 1;

    if (!object_path || !runtime_path) {
        // nothing to do, temp_file already said what went wrong
    } else if (!codegen_object(module, object_path, false, NULL, error)) {
        // the caller reports it
    } else if (write_file(runtime_path, runtime_source)) {
        status = link_object(object_path, runtime_path, out_path);
    }

    if (object_path)
        remove(object_path);
    if (runtime_path)
        remove(runtime_path);
    free(object_path);
    free(runtime_path);
    return status;
}

// a codegen error is left in error with message[0] set
static int emit(const IrModule *module, char mode, const char *out_path, CodegenError *error) {
    *error = (CodegenError){0};
    switch (mode) {
        case 'i':
            ir_module_print(stdout, module);
            return 0;

        case 'l':
            return codegen_print(stdout, module, error) ? 0 : 1;

        default:
            if (freestanding)
                return codegen_object(module, out_path, true, target_arch, error) ? 0 : 1;
            return build(module, out_path, error);
    }
}

// colors only for a person at a terminal, and never when NO_COLOR is set
static bool use_color(void) {
    const char *no_color = getenv("NO_COLOR");
    return !(no_color && *no_color) && platform_color_terminal();
}

// path:line:col: error: message, then the line itself with a caret under the column
// help is how to fix it, null or empty when there is nothing to add
static void report(const char *path, const char *source, uint32_t line, uint32_t column, const char *message,
                   const char *help) {
    bool color = use_color();
    fprintf(stderr, "%s%s:%u:%u:%s %serror:%s %s\n", color ? "\033[1m" : "", path, line, column, color ? "\033[0m" : "",
            color ? "\033[1;31m" : "", color ? "\033[0m" : "", message);

    const char *start = source;
    for (uint32_t n = 1; start && n < line; n++) {
        start = strchr(start, '\n');
        start = start ? start + 1 : NULL;
    }
    if (!start || line == 0)
        return;

    size_t length = strcspn(start, "\r\n");
    int width = snprintf(NULL, 0, "%u", line);
    fprintf(stderr, " %u | %.*s\n %*s | ", line, (int)length, start, width, "");

    // tabs stay tabs so the caret lines up, the rest of a utf-8 char takes no room
    for (uint32_t i = 0; i + 1 < column && i < length; i++) {
        unsigned char c = (unsigned char)start[i];
        if (c == '\t')
            fputc('\t', stderr);
        else if ((c & 0xC0) != 0x80)
            fputc(' ', stderr);
    }
    fprintf(stderr, "%s^%s\n", color ? "\033[1;31m" : "", color ? "\033[0m" : "");
    if (help && help[0])
        fprintf(stderr, " %*s = %shelp:%s %s\n", width, "", color ? "\033[1;36m" : "", color ? "\033[0m" : "", help);
}

// every file of a program, the main one first. sources stay alive because tokens point into them
typedef struct {
    char **paths;
    char **sources;
    AstProgram **programs;
    // 0 not loaded, 1 loading, 2 done, a 1 seen again is an import cycle
    int *states;
    size_t count;
    size_t capacity;
    // the order the files go into the program, each after the files it imports
    size_t *order;
    size_t order_count;
    const char *root_dir;
} Loader;

static void loader_free(Loader *loader) {
    for (size_t i = 0; i < loader->count; i++) {
        free(loader->paths[i]);
        free(loader->sources[i]);
        ast_program_free(loader->programs[i]);
    }
    free(loader->paths);
    free(loader->sources);
    free(loader->programs);
    free(loader->states);
    free(loader->order);
}

static bool loader_grow(Loader *loader) {
    if (loader->count < loader->capacity)
        return true;

    size_t cap = loader->capacity == 0 ? 4 : loader->capacity * 2;
    char **paths = realloc(loader->paths, cap * sizeof(char *));
    if (paths)
        loader->paths = paths;
    char **sources = realloc(loader->sources, cap * sizeof(char *));
    if (sources)
        loader->sources = sources;
    AstProgram **programs = realloc(loader->programs, cap * sizeof(AstProgram *));
    if (programs)
        loader->programs = programs;
    int *states = realloc(loader->states, cap * sizeof(int));
    if (states)
        loader->states = states;
    size_t *order = realloc(loader->order, cap * sizeof(size_t));
    if (order)
        loader->order = order;
    if (!paths || !sources || !programs || !states || !order) {
        fprintf(stderr, "out of memory\n");
        return false;
    }
    loader->capacity = cap;
    return true;
}

// import a.b names root_dir/a/b.nili, whichever file the import is in
static char *import_path(const char *root_dir, const AstStmt *stmt) {
    size_t length = strlen(root_dir) + strlen(".nili") + 2;
    for (size_t i = 0; i < stmt->as.import.count; i++)
        length += stmt->as.import.path[i].length + 1;

    char *path = malloc(length);
    if (!path)
        return NULL;

    size_t used = (size_t)snprintf(path, length, "%s", root_dir);
    for (size_t i = 0; i < stmt->as.import.count; i++) {
        Token part = stmt->as.import.path[i];
        used += (size_t)snprintf(path + used, length - used, "/%.*s", (int)part.length, part.start);
    }
    snprintf(path + used, length - used, ".nili");
    return path;
}

// loads a file and everything it imports, path is taken over. index gets where it landed
static bool load_file(Loader *loader, char *path, size_t *index) {
    for (size_t i = 0; i < loader->count; i++) {
        if (strcmp(loader->paths[i], path) == 0) {
            free(path);
            if (loader->states[i] == 1) {
                fprintf(stderr, "%s: import cycle\n", loader->paths[i]);
                return false;
            }
            *index = i;
            return true;
        }
    }

    if (!loader_grow(loader)) {
        free(path);
        return false;
    }

    size_t at = loader->count++;
    loader->paths[at] = path;
    loader->sources[at] = strcmp(path, core_path) == 0 ? copy_text(core_source, strlen(core_source)) : read_file(path);
    if (!loader->sources[at] && strcmp(path, core_path) == 0)
        fprintf(stderr, "out of memory\n");
    loader->programs[at] = NULL;
    loader->states[at] = 1;
    *index = at;
    if (!loader->sources[at])
        return false;

    Lexer lexer;
    lexer_init(&lexer, loader->sources[at]);
    Parser parser;
    parser_init(&parser, &lexer);
    AstProgram *program = parser_parse(&parser);
    loader->programs[at] = program;
    if (!program) {
        report(path, loader->sources[at], parser.error_line, parser.error_column, parser.error_message,
               NULL);
        return false;
    }

    for (size_t i = 0; i < program->count; i++) {
        AstStmt *stmt = program->stmts[i];
        if (stmt->kind != AST_STMT_IMPORT)
            continue;

        char *imported = import_path(loader->root_dir, stmt);
        size_t found;
        if (!imported) {
            fprintf(stderr, "out of memory\n");
            return false;
        }
        if (!load_file(loader, imported, &found))
            return false;
        // the arrays may have moved while loading the import
        loader->programs[at]->stmts[i]->as.import.module = (uint32_t)found;
    }

    loader->states[at] = 2;
    loader->order[loader->order_count++] = at;
    return true;
}

// one program from all the files, statements remember which file they are from
static AstProgram *merge(Loader *loader) {
    size_t total = 0;
    for (size_t i = 0; i < loader->count; i++)
        total += loader->programs[i]->count;

    AstProgram *program = calloc(1, sizeof(AstProgram));
    AstStmt **stmts = calloc(total + 1, sizeof(AstStmt *));
    AstModule *modules = calloc(loader->count, sizeof(AstModule));
    if (!program || !stmts || !modules) {
        free(program);
        free(stmts);
        free(modules);
        fprintf(stderr, "out of memory\n");
        return NULL;
    }

    for (size_t n = 0; n < loader->order_count; n++) {
        size_t m = loader->order[n];
        AstProgram *part = loader->programs[m];
        for (size_t i = 0; i < part->count; i++) {
            AstStmt *stmt = part->stmts[i];
            stmt->module = (uint32_t)m;
            for (size_t k = 0; stmt->kind == AST_STMT_IMPL && k < stmt->as.impl.count; k++)
                stmt->as.impl.methods[k]->module = (uint32_t)m;
            stmts[program->count++] = stmt;
        }
        part->count = 0;
    }

    for (size_t m = 0; m < loader->count; m++)
        modules[m].path = loader->paths[m];

    // a module is called by the last part of the import that found it
    for (size_t i = 0; i < program->count; i++) {
        AstStmt *stmt = stmts[i];
        if (stmt->kind == AST_STMT_IMPORT)
            modules[stmt->as.import.module].name = stmt->as.import.path[stmt->as.import.count - 1];
    }

    program->stmts = stmts;
    program->modules = modules;
    program->module_count = loader->count;
    return program;
}

static char *dir_of(const char *path) {
    const char *slash = NULL;
    for (const char *c = path; *c; c++) {
        if (platform_is_separator(*c))
            slash = c;
    }
    size_t length = slash ? (size_t)(slash - path) : 1;
    char *dir = malloc(length + 1);
    if (!dir)
        return NULL;
    if (slash)
        memcpy(dir, path, length);
    else
        dir[0] = '.';
    dir[length] = '\0';
    return dir;
}

// mode is the flag letter: p prints the ast, c only checks, i prints the ir,
// l prints llvm ir and b builds out_path
static int run_frontend(const char *path, char mode, const char *out_path) {
    char *root_dir = dir_of(path);
    char *root = malloc(strlen(path) + 1);
    if (!root_dir || !root) {
        free(root_dir);
        free(root);
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    strcpy(root, path);

    Loader loader = {.root_dir = root_dir};
    size_t unused;
    bool loaded = load_file(&loader, root, &unused);
    // String, Vec and the rest come from the core in a freestanding build
    if (loaded && freestanding && mode == 'b') {
        char *core = copy_text(core_path, strlen(core_path));
        loaded = core && load_file(&loader, core, &unused);
        if (!core)
            fprintf(stderr, "out of memory\n");
    }
    AstProgram *program = loaded ? merge(&loader) : NULL;
    if (!program) {
        loader_free(&loader);
        free(root_dir);
        return 1;
    }

    int status = 0;
    if (mode == 'p') {
        ast_program_print(stdout, program);
    } else {
        Sema sema;
        if (!sema_check(&sema, program)) {
            for (size_t i = 0; i < sema.error_count; i++) {
                const SemaError *error = &sema.errors[i];
                report(program->modules[error->module].path, loader.sources[error->module], error->line, error->column,
                       error->message, error->help);
            }
            status = 1;
        }

        IrModule *module = status == 0 && mode != 'c' ? ir_lower(program) : NULL;
        if (module) {
            // shortcut: panics name the main file even inside an imported one, until instructions carry their file
            module->source_name = path;
            CodegenError error;
            status = emit(module, mode, out_path, &error);
            if (error.message[0] && error.line > 0)
                report(program->modules[error.file].path, loader.sources[error.file], error.line, error.column,
                       error.message, NULL);
            else if (error.message[0])
                fprintf(stderr, "error: %s\n", error.message);
            ir_module_free(module);
        } else if (status == 0 && mode != 'c') {
            fprintf(stderr, "%s: out of memory\n", path);
            status = 1;
        }
    }

    ast_program_free(program);
    loader_free(&loader);
    free(root_dir);
    return status;
}

// the release workflow checks this against the tag
static const char version[] = "0.1.0";

int main(int argc, char **argv) {
    platform_init();
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("nili %s\n", version);
        return 0;
    }

    if (argc == 3 && strcmp(argv[1], "-t") == 0)
        return tokenize(argv[2]);

    if (argc == 3 && (strcmp(argv[1], "-p") == 0 || strcmp(argv[1], "-c") == 0 ||
                      strcmp(argv[1], "-i") == 0 || strcmp(argv[1], "-l") == 0))
        return run_frontend(argv[2], argv[1][1], NULL);

    // nili build file -o out -lfoo -lbar, only -l flags so cc never gets anything else from here.
    // nili build file -o out.o --freestanding [--target cpu] makes an object for a kernel instead
    freestanding = (argc == 6 || (argc == 8 && strcmp(argv[6], "--target") == 0)) &&
                   strcmp(argv[5], "--freestanding") == 0;
    target_arch = freestanding && argc == 8 ? argv[7] : NULL;
    bool flags_ok = true;
    for (int i = 5; i < argc && !freestanding; i++)
        flags_ok = flags_ok && strncmp(argv[i], "-l", 2) == 0 && argv[i][2] != '\0';
    if (argc >= 5 && flags_ok && strcmp(argv[1], "build") == 0 && strcmp(argv[3], "-o") == 0) {
        link_flags = freestanding ? NULL : argv + 5;
        link_flag_count = freestanding ? 0 : argc - 5;
        return run_frontend(argv[2], 'b', argv[4]);
    }

    fprintf(stderr, "usage: nili -t|-p|-c|-i|-l <file>\n"
                    "       nili build <file> -o <out> [-lname...]\n"
                    "       nili build <file> -o <out.o> --freestanding [--target x86_64|aarch64|riscv64]\n"
                    "       nili --version\n");
    return 1;
}
