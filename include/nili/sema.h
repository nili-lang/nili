#ifndef NILI_SEMA_H
#define NILI_SEMA_H

#include <stdbool.h>
#include <stdint.h>

#include <nili/ast.h>

typedef struct {
    bool had_error;
    uint32_t error_line;
    uint32_t error_column;
    char error_message[128];

    uint32_t loop_depth;

    // an ikwid panic may return, then code after a panic call is not dead
    bool panic_overridden;
} Sema;

bool sema_check(Sema *sema, AstProgram *program);

#endif
