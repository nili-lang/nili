#include <nili/ir.h>

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

void ir_module_free(IrModule *module) {
    if (!module)
        return;

    for (size_t f = 0; f < module->func_count; f++) {
        IrFunction *func = &module->funcs[f];

        for (size_t b = 0; b < func->block_count; b++) {
            IrBlock *block = &func->blocks[b];
            for (size_t i = 0; i < block->count; i++)
                free(block->instrs[i].args);
            free(block->instrs);
        }

        free(func->blocks);
        free(func->slots);
        free(func->param_types);
        free(func->owned_name);
    }

    free(module->funcs);
    free(module->globals);
    free(module);
}

const char *ir_builtin_name(IrBuiltin builtin) {
    switch (builtin) {
        case IR_BUILTIN_PRINT: return "print";
        case IR_BUILTIN_PANIC: return "panic";
        case IR_BUILTIN_RUNTIME: return "runtime";
    }

    return "?";
}

static const char *op_name(IrOp op) {
    switch (op) {
        case IR_LOAD: return "load";
        case IR_STORE: return "store";
        case IR_NEG: return "neg";
        case IR_NOT: return "not";
        case IR_CONVERT: return "convert";
        case IR_ADD: return "add";
        case IR_SUB: return "sub";
        case IR_MUL: return "mul";
        case IR_DIV: return "div";
        case IR_REM: return "rem";
        case IR_AND: return "and";
        case IR_OR: return "or";
        case IR_XOR: return "xor";
        case IR_SHL: return "shl";
        case IR_SHR: return "shr";
        case IR_WRAP_ADD: return "wrap_add";
        case IR_WRAP_SUB: return "wrap_sub";
        case IR_WRAP_MUL: return "wrap_mul";
        case IR_EQ: return "eq";
        case IR_NE: return "ne";
        case IR_LT: return "lt";
        case IR_LE: return "le";
        case IR_GT: return "gt";
        case IR_GE: return "ge";
        case IR_ADDR: return "addr";
        case IR_INDEX: return "index";
        case IR_READ: return "read";
        case IR_WRITE: return "write";
        case IR_FIELD: return "field";
        case IR_ARRAY: return "array";
        case IR_STRUCT: return "struct";
        case IR_FILL: return "fill";
        case IR_SLICE: return "slice";
        case IR_LEN: return "len";
        case IR_BOX: return "box";
        case IR_DROP: return "drop";
        case IR_VEC_PUSH: return "vec.push";
        case IR_VEC_POP: return "vec.pop";
        case IR_VEC_INSERT: return "vec.insert";
        case IR_VEC_REMOVE: return "vec.remove";
        case IR_VEC_CLEAR: return "vec.clear";
        case IR_VEC_CONTAINS: return "vec.contains";
        case IR_VEC_FROM: return "vec.from";
        case IR_VEC_CLONE: return "vec.clone";
        case IR_VEC_PTR: return "vec.ptr";
        case IR_PTR_READ: return "ptr_read";
        case IR_PTR_WRITE: return "ptr_write";
        case IR_PTR_OFFSET: return "ptr_offset";
        case IR_FUNC_ADDR: return "func_addr";
        case IR_SIZE_OF: return "size_of";
        case IR_ALIGN_OF: return "align_of";
        case IR_ASM: return "asm";
        case IR_MAP_INSERT: return "map.insert";
        case IR_MAP_GET: return "map.get";
        case IR_MAP_CONTAINS: return "map.contains";
        case IR_MAP_REMOVE: return "map.remove";
        case IR_MAP_KEYS: return "map.keys";
        case IR_MAP_CLEAR: return "map.clear";
        case IR_MAP_AT: return "map.at";
        case IR_CALL: return "call";
        case IR_RET: return "ret";
        case IR_JMP: return "jmp";
        case IR_BR: return "br";
        case IR_UNREACHABLE: return "unreachable";
    }

    return "?";
}

static void print_token(FILE *out, Token token) {
    fprintf(out, "%.*s", (int)token.length, token.start);
}

static void print_float(FILE *out, double value) {
    char text[64];
    snprintf(text, sizeof(text), "%.17g", value);

    // keep floats looking like floats so 1.0 doesnt print as 1
    fputs(text, out);
    if (!strpbrk(text, ".eni"))
        fputs(".0", out);
}

static void print_operand(FILE *out, IrOperand operand) {
    switch (operand.kind) {
        case IR_OPERAND_NONE:
            break;
        case IR_OPERAND_TEMP:
            fprintf(out, "%%%" PRIu32, operand.as.index);
            break;
        case IR_OPERAND_PARAM:
            fprintf(out, "arg%" PRIu32, operand.as.index);
            break;
        case IR_OPERAND_INT:
            if (type_is_signed(operand.type))
                fprintf(out, "%" PRId64, (int64_t)operand.as.int_value);
            else
                fprintf(out, "%" PRIu64, operand.as.int_value);
            break;
        case IR_OPERAND_FLOAT:
            print_float(out, operand.as.float_value);
            break;
        case IR_OPERAND_BOOL:
            fputs(operand.as.bool_value ? "true" : "false", out);
            break;
        case IR_OPERAND_STR:
            fputc('"', out);
            print_token(out, operand.as.str);
            fputc('"', out);
            break;
        case IR_OPERAND_ZERO:
            fputs("zero", out);
            break;
    }
}

static void print_slot_name(FILE *out, IrSlot slot) {
    print_token(out, slot.name);
    if (slot.version > 0)
        fprintf(out, ".%" PRIu32, slot.version);
}

static void print_slot(FILE *out, const IrModule *module, const IrFunction *func, IrSlotRef ref) {
    if (ref.is_global) {
        fputc('@', out);
        print_slot_name(out, module->globals[ref.index]);
    } else {
        print_slot_name(out, func->slots[ref.index]);
    }
}

static void print_instr(FILE *out, const IrModule *module, const IrFunction *func, const IrInstr *instr) {
    fputs("  ", out);

    if (instr->dst.kind != IR_OPERAND_NONE) {
        print_operand(out, instr->dst);
        fprintf(out, ": %s = ", type_name(instr->dst.type));
    }

    fputs(op_name(instr->op), out);

    switch (instr->op) {
        case IR_LOAD:
        case IR_ADDR:
            fputc(' ', out);
            print_slot(out, module, func, instr->slot);
            break;

        case IR_STORE:
            fputc(' ', out);
            print_slot(out, module, func, instr->slot);
            fputs(", ", out);
            print_operand(out, instr->a);
            break;

        case IR_NEG:
        case IR_NOT:
        case IR_CONVERT:
        case IR_READ:
        case IR_FILL:
        case IR_LEN:
        case IR_BOX:
        case IR_DROP:
        case IR_RET:
            if (instr->a.kind != IR_OPERAND_NONE) {
                fputc(' ', out);
                print_operand(out, instr->a);
            }
            break;

        case IR_ADD:
        case IR_SUB:
        case IR_MUL:
        case IR_DIV:
        case IR_REM:
        case IR_AND:
        case IR_OR:
        case IR_XOR:
        case IR_SHL:
        case IR_SHR:
        case IR_WRAP_ADD:
        case IR_WRAP_SUB:
        case IR_WRAP_MUL:
        case IR_EQ:
        case IR_NE:
        case IR_LT:
        case IR_LE:
        case IR_GT:
        case IR_GE:
        case IR_INDEX:
        case IR_FIELD:
        case IR_WRITE:
            fputc(' ', out);
            print_operand(out, instr->a);
            fputs(", ", out);
            print_operand(out, instr->b);
            break;

        case IR_CALL:
            if (instr->is_builtin) {
                const char *name = instr->builtin == IR_BUILTIN_RUNTIME ? instr->runtime : ir_builtin_name(instr->builtin);
                fprintf(out, " builtin %s(", name);
            } else {
                fputs(" @", out);
                print_token(out, module->funcs[instr->func].name);
                fputc('(', out);
            }
            for (size_t i = 0; i < instr->arg_count; i++) {
                if (i > 0)
                    fputs(", ", out);
                print_operand(out, instr->args[i]);
            }
            fputc(')', out);
            break;

        case IR_SLICE:
            fputc(' ', out);
            print_operand(out, instr->a);
            fputs(", ", out);
            print_operand(out, instr->b);
            fputs(", ", out);
            print_operand(out, instr->c);
            break;

        // whichever of a, b and c are there
        case IR_VEC_PUSH:
        case IR_VEC_POP:
        case IR_VEC_INSERT:
        case IR_VEC_REMOVE:
        case IR_VEC_CLEAR:
        case IR_VEC_CONTAINS:
        case IR_VEC_FROM:
        case IR_VEC_CLONE:
        case IR_VEC_PTR:
        case IR_PTR_READ:
        case IR_PTR_WRITE:
        case IR_PTR_OFFSET:
        case IR_MAP_INSERT:
        case IR_MAP_GET:
        case IR_MAP_CONTAINS:
        case IR_MAP_REMOVE:
        case IR_MAP_KEYS:
        case IR_MAP_CLEAR:
        case IR_MAP_AT: {
            const IrOperand *operands[] = {&instr->a, &instr->b, &instr->c};
            for (size_t i = 0; i < 3 && operands[i]->kind != IR_OPERAND_NONE; i++) {
                fputs(i > 0 ? ", " : " ", out);
                print_operand(out, *operands[i]);
            }
            break;
        }

        case IR_ASM:
            fputc(' ', out);
            print_operand(out, instr->a);
            fputs(", ", out);
            print_operand(out, instr->b);
            for (size_t i = 0; i < instr->arg_count; i++) {
                fputs(", ", out);
                print_operand(out, instr->args[i]);
            }
            break;

        case IR_ARRAY:
        case IR_STRUCT:
            for (size_t i = 0; i < instr->arg_count; i++) {
                fputs(i > 0 ? ", " : " ", out);
                print_operand(out, instr->args[i]);
            }
            break;

        case IR_SIZE_OF:
        case IR_ALIGN_OF:
            fprintf(out, " %s", type_name(instr->a.type));
            break;

        case IR_FUNC_ADDR:
            fputs(" @", out);
            print_token(out, module->funcs[instr->func].name);
            break;

        case IR_JMP:
            fprintf(out, " bb%" PRIu32, instr->then_block);
            break;

        case IR_BR:
            fputc(' ', out);
            print_operand(out, instr->a);
            fprintf(out, ", bb%" PRIu32 ", bb%" PRIu32, instr->then_block, instr->else_block);
            break;

        case IR_UNREACHABLE:
            break;
    }

    fputc('\n', out);
}

static void print_func(FILE *out, const IrModule *module, const IrFunction *func) {
    fputs(func->is_export ? "export func " : "func ", out);
    print_token(out, func->name);
    fputc('(', out);
    for (size_t i = 0; i < func->param_count; i++) {
        if (i > 0)
            fputs(", ", out);
        fputs(type_name(func->param_types[i]), out);
    }
    fputc(')', out);
    if (func->return_type != TYPE_VOID)
        fprintf(out, " -> %s", type_name(func->return_type));
    fputc('\n', out);

    for (size_t i = 0; i < func->slot_count; i++) {
        fputs("  slot ", out);
        print_slot_name(out, func->slots[i]);
        fprintf(out, ": %s\n", type_name(func->slots[i].type));
    }

    for (size_t b = 0; b < func->block_count; b++) {
        fprintf(out, "bb%zu:\n", b);
        for (size_t i = 0; i < func->blocks[b].count; i++)
            print_instr(out, module, func, &func->blocks[b].instrs[i]);
    }
}

void ir_module_print(FILE *out, const IrModule *module) {
    for (size_t i = 0; i < module->global_count; i++) {
        fputs("global @", out);
        print_slot_name(out, module->globals[i]);
        fprintf(out, ": %s", type_name(module->globals[i].type));
        if (module->globals[i].align > 0)
            fprintf(out, " align %u", module->globals[i].align);
        fputc('\n', out);
    }

    for (size_t i = 0; i < module->func_count; i++) {
        if (i > 0 || module->global_count > 0)
            fputc('\n', out);
        print_func(out, module, &module->funcs[i]);
    }
}
