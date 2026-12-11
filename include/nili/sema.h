#ifndef NILI_SEMA_H
#define NILI_SEMA_H

#include <stdbool.h>
#include <stdint.h>

#include <nili/ast.h>

typedef struct {
    uint32_t line;
    uint32_t column;
    uint32_t module;
    char message[128];
    // how to fix it, empty when there is nothing to add
    char help[160];
} SemaError;

// a broken function does not stop the others from being checked, up to this many errors
enum { SEMA_MAX_ERRORS = 10 };

typedef struct {
    bool had_error;
    // the last set_error made a new entry in errors, so a help can go with it
    bool recorded;
    uint32_t error_line;
    uint32_t error_column;
    // the file the error is in, an index into the program's modules
    uint32_t error_module;
    char error_message[128];

    // every error so far, the first one is also in the fields above
    SemaError errors[SEMA_MAX_ERRORS];
    size_t error_count;

    // the file being checked, its imports decide what module.name means
    uint32_t module;

    // what the function being checked returns, ? needs it
    Type return_type;

    uint32_t loop_depth;
    // inside a defer the loops outside it do not count, and nothing may leave or move
    uint32_t defer_depth;
    // inside ikwid { } or an ikwid func, where extern calls and raw memory are allowed
    uint32_t ikwid_depth;

    // an ikwid panic may return, then code after a panic call is not dead
    bool panic_overridden;

    // the copies made of generic functions and types, only alive during sema_check
    struct SemaGenerics *generics;
} Sema;

bool sema_check(Sema *sema, AstProgram *program);

#endif
