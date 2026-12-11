#ifndef NILI_CODEGEN_H
#define NILI_CODEGEN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include <nili/ir.h>

// both write a message into error and return false when something goes wrong
bool codegen_print(FILE *out, const IrModule *module, char *error, size_t error_size);
// freestanding leaves out libc, the runtime and the c main, for a kernel to link itself
bool codegen_object(const IrModule *module, const char *path, bool freestanding, char *error, size_t error_size);

#endif
