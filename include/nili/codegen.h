#ifndef NILI_CODEGEN_H
#define NILI_CODEGEN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include <nili/ir.h>

typedef struct {
    char message[256];
    // the module and place in it, line 0 when it belongs to no one place
    uint32_t file;
    uint32_t line;
    uint32_t column;
} CodegenError;

// both fill in error and return false when something goes wrong
bool codegen_print(FILE *out, const IrModule *module, CodegenError *error);
// freestanding leaves out libc, the runtime and the c main, for a kernel to link itself.
// arch is x86_64, aarch64 or riscv64 for a freestanding object, NULL for the cpu the compiler runs on
bool codegen_object(const IrModule *module, const char *path, bool freestanding, const char *arch,
                    CodegenError *error);

#endif
