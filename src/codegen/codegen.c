#include <nili/codegen.h>
#include <nili/lexer.h>

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include <llvm-c/Analysis.h>
#include <llvm-c/Core.h>
#include <llvm-c/Target.h>
#include <llvm-c/TargetMachine.h>
#include <llvm-c/Transforms/PassBuilder.h>

typedef struct {
    const IrModule *ir;
    LLVMContextRef context;
    LLVMModuleRef module;
    LLVMBuilderRef builder;

    LLVMTypeRef str_type;
    LLVMTypeRef printf_type;
    LLVMValueRef printf_func;
    LLVMTypeRef memcmp_type;
    LLVMValueRef memcmp_func;
    LLVMTypeRef panic_type;
    LLVMValueRef panic_func;
    LLVMTypeRef panic_index_type;
    LLVMValueRef panic_index_func;
    LLVMTypeRef panic_slice_type;
    LLVMValueRef panic_slice_func;
    LLVMTypeRef slice_type;
    LLVMTypeRef string_type;
    LLVMTypeRef vec_type;
    LLVMTypeRef format_float_type;
    LLVMValueRef format_float_func;
    LLVMTypeRef malloc_type;
    LLVMValueRef malloc_func;
    LLVMTypeRef free_type;
    LLVMValueRef free_func;

    // one drop function per owned type, made the first time it is needed
    Type *drop_types;
    LLVMValueRef *drop_funcs;
    size_t drop_count;
    size_t drop_capacity;
    LLVMValueRef source_name;

    LLVMValueRef *funcs;
    LLVMTypeRef *func_types;
    LLVMValueRef *globals;

    // per function state
    LLVMValueRef func;
    LLVMValueRef *slots;
    LLVMValueRef *temps;
    // addresses inside a packed struct, what goes through them may sit on any byte
    bool *unaligned;
    LLVMBasicBlockRef *blocks;

    CodegenError *error;
    // no libc, no runtime and no c main: an object for a kernel to link
    bool freestanding;
    // set when llvm reported an error through on_diagnostic
    bool llvm_failed;
} Codegen;

static bool fail(Codegen *gen, const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(gen->error->message, sizeof(gen->error->message), format, args);
    va_end(args);
    return false;
}

static void place_error(Codegen *gen, const IrInstr *instr) {
    gen->error->file = instr->file;
    gen->error->line = instr->line;
    gen->error->column = instr->column;
}

static void emit_check(Codegen *gen, const IrInstr *instr, LLVMValueRef failed, const char *message);

static LLVMTypeRef llvm_type(Codegen *gen, Type type);

// made once per module and found again by name, struct names are unique in a program
static LLVMTypeRef struct_type(Codegen *gen, const TypeInfo *info) {
    size_t length = strlen(info->name);
    char *name = malloc(length + 6);
    if (!name)
        return LLVMVoidTypeInContext(gen->context);
    memcpy(name, "nili.", 5);
    memcpy(name + 5, info->name, length + 1);

    // an enum starts with its tag
    unsigned skip = info->kind == TYPE_KIND_ENUM;
    LLVMTypeRef type = LLVMGetTypeByName2(gen->context, name);
    if (!type) {
        type = LLVMStructCreateNamed(gen->context, name);
        LLVMTypeRef *fields = calloc(info->field_count + 2, sizeof(LLVMTypeRef));
        if (fields && skip)
            fields[0] = LLVMInt64TypeInContext(gen->context);
        for (size_t i = 0; fields && i < info->field_count; i++)
            fields[i + skip] = llvm_type(gen, info->field_types[i]);
        LLVMStructSetBody(type, fields, (unsigned)info->field_count + skip, info->is_packed);
        free(fields);
    }

    free(name);
    return type;
}

static LLVMTypeRef llvm_type(Codegen *gen, Type type) {
    switch (type) {
        case TYPE_INT:
        case TYPE_UINT:
            return LLVMInt64TypeInContext(gen->context);
        case TYPE_FLOAT:
            return LLVMDoubleTypeInContext(gen->context);
        case TYPE_F32:
            return LLVMFloatTypeInContext(gen->context);
        case TYPE_I8:
        case TYPE_U8:
            return LLVMInt8TypeInContext(gen->context);
        case TYPE_I16:
        case TYPE_U16:
            return LLVMInt16TypeInContext(gen->context);
        case TYPE_I32:
        case TYPE_U32:
            return LLVMInt32TypeInContext(gen->context);
        case TYPE_BOOL:
            return LLVMInt1TypeInContext(gen->context);
        case TYPE_CHAR:
            return LLVMInt32TypeInContext(gen->context);
        case TYPE_STR:
            return gen->str_type;
        case TYPE_STRING:
            return gen->string_type;
    }

    const TypeInfo *info = type_info(type);
    if (info && info->kind == TYPE_KIND_ARRAY)
        return LLVMArrayType2(llvm_type(gen, info->elem), info->length);
    if (info && (info->kind == TYPE_KIND_PTR || info->kind == TYPE_KIND_BOX || info->kind == TYPE_KIND_REF))
        return LLVMPointerTypeInContext(gen->context, 0);
    if (info && info->kind == TYPE_KIND_SLICE)
        return gen->slice_type;
    // a map has the same three fields, entries instead of items
    if (info && (info->kind == TYPE_KIND_VEC || info->kind == TYPE_KIND_MAP))
        return gen->vec_type;
    // shortcut: variants do not share storage, an enum is as big as all its values together.
    // move to a union of bytes once enum sizes matter
    if (info && (info->kind == TYPE_KIND_STRUCT || info->kind == TYPE_KIND_ENUM))
        return struct_type(gen, info);
    return LLVMVoidTypeInContext(gen->context);
}

// every nili symbol gets a prefix so it never clashes with libc
static char *symbol_name(Token name) {
    char *text = malloc(name.length + 6);
    if (!text)
        return NULL;

    memcpy(text, "nili.", 5);
    memcpy(text + 5, name.start, name.length);
    text[name.length + 5] = '\0';
    return text;
}

static size_t encode_utf8(uint32_t value, char *out) {
    if (value < 0x80) {
        out[0] = (char)value;
        return 1;
    }
    if (value < 0x800) {
        out[0] = (char)(0xC0 | (value >> 6));
        out[1] = (char)(0x80 | (value & 0x3F));
        return 2;
    }
    if (value < 0x10000) {
        out[0] = (char)(0xE0 | (value >> 12));
        out[1] = (char)(0x80 | ((value >> 6) & 0x3F));
        out[2] = (char)(0x80 | (value & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (value >> 18));
    out[1] = (char)(0x80 | ((value >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((value >> 6) & 0x3F));
    out[3] = (char)(0x80 | (value & 0x3F));
    return 4;
}

// escapes never decode to more bytes than they are written with, so raw.length is enough
static bool decode_string(Codegen *gen, Token raw, char **out, size_t *out_length) {
    char *text = malloc(raw.length + 1);
    if (!text)
        return fail(gen, "out of memory");

    size_t length = 0;
    for (size_t i = 0; i < raw.length;) {
        uint32_t value;
        size_t used = lexer_decode_char(raw.start + i, raw.length - i, &value);
        if (used == 0) {
            free(text);
            return fail(gen, "invalid string literal");
        }

        i += used;
        length += encode_utf8(value, text + length);
    }

    *out = text;
    *out_length = length;
    return true;
}

static LLVMValueRef const_str(Codegen *gen, const char *bytes, size_t length) {
    LLVMValueRef data = LLVMConstStringInContext2(gen->context, bytes, length, true);
    LLVMValueRef global = LLVMAddGlobal(gen->module, LLVMTypeOf(data), "str");
    LLVMSetInitializer(global, data);
    LLVMSetGlobalConstant(global, true);
    LLVMSetLinkage(global, LLVMPrivateLinkage);
    LLVMSetUnnamedAddress(global, LLVMGlobalUnnamedAddr);

    LLVMValueRef fields[] = {
        global,
        LLVMConstInt(LLVMInt64TypeInContext(gen->context), length, false)
    };
    return LLVMConstNamedStruct(gen->str_type, fields, 2);
}

// c strings for printf, they need the trailing zero
static LLVMValueRef const_cstr(Codegen *gen, const char *text) {
    LLVMValueRef data = LLVMConstStringInContext2(gen->context, text, strlen(text), false);
    LLVMValueRef global = LLVMAddGlobal(gen->module, LLVMTypeOf(data), "fmt");
    LLVMSetInitializer(global, data);
    LLVMSetGlobalConstant(global, true);
    LLVMSetLinkage(global, LLVMPrivateLinkage);
    LLVMSetUnnamedAddress(global, LLVMGlobalUnnamedAddr);
    return global;
}

static bool operand(Codegen *gen, IrOperand op, LLVMValueRef *out) {
    switch (op.kind) {
        case IR_OPERAND_NONE:
            *out = NULL;
            return true;
        case IR_OPERAND_TEMP:
            *out = gen->temps[op.as.index];
            return true;
        case IR_OPERAND_PARAM:
            *out = LLVMGetParam(gen->func, op.as.index);
            return true;
        // llvm keeps bits above the width it is given, and folding later reads them, so they are cut here
        case IR_OPERAND_INT: {
            unsigned bits = op.type == TYPE_CHAR ? 32 : type_bits(op.type);
            uint64_t value = bits < 64 ? op.as.int_value & (((uint64_t)1 << bits) - 1) : op.as.int_value;
            *out = LLVMConstInt(llvm_type(gen, op.type), value, false);
            return true;
        }
        case IR_OPERAND_FLOAT:
            *out = LLVMConstReal(llvm_type(gen, op.type), op.as.float_value);
            return true;
        case IR_OPERAND_BOOL:
            *out = LLVMConstInt(llvm_type(gen, TYPE_BOOL), op.as.bool_value, false);
            return true;
        case IR_OPERAND_ZERO:
            *out = LLVMConstNull(llvm_type(gen, op.type));
            return true;
        case IR_OPERAND_STR: {
            char *bytes;
            size_t length;
            if (!decode_string(gen, op.as.str, &bytes, &length))
                return false;
            *out = const_str(gen, bytes, length);
            free(bytes);
            return true;
        }
    }

    return true;
}

static LLVMValueRef slot_ptr(Codegen *gen, IrSlotRef ref) {
    return ref.is_global ? gen->globals[ref.index] : gen->slots[ref.index];
}

static LLVMTypeRef slot_type(Codegen *gen, const IrFunction *func, IrSlotRef ref) {
    Type type = ref.is_global ? gen->ir->globals[ref.index].type : func->slots[ref.index].type;
    return llvm_type(gen, type);
}

static LLVMValueRef str_equal(Codegen *gen, LLVMValueRef a, LLVMValueRef b) {
    LLVMBuilderRef builder = gen->builder;
    LLVMValueRef a_ptr = LLVMBuildExtractValue(builder, a, 0, "");
    LLVMValueRef a_len = LLVMBuildExtractValue(builder, a, 1, "");
    LLVMValueRef b_ptr = LLVMBuildExtractValue(builder, b, 0, "");
    LLVMValueRef b_len = LLVMBuildExtractValue(builder, b, 1, "");

    // memcmp only runs over the bytes when the lengths match, otherwise over zero bytes
    LLVMValueRef same_len = LLVMBuildICmp(builder, LLVMIntEQ, a_len, b_len, "");
    LLVMValueRef zero = LLVMConstInt(LLVMInt64TypeInContext(gen->context), 0, false);
    LLVMValueRef count = LLVMBuildSelect(builder, same_len, a_len, zero, "");

    LLVMValueRef args[] = {a_ptr, b_ptr, count};
    LLVMValueRef result = LLVMBuildCall2(builder, gen->memcmp_type, gen->memcmp_func, args, 3, "");
    LLVMValueRef same_bytes = LLVMBuildICmp(
        builder, LLVMIntEQ, result, LLVMConstInt(LLVMInt32TypeInContext(gen->context), 0, false), ""
    );

    return LLVMBuildAnd(builder, same_len, same_bytes, "");
}

// below, at or above 0 like memcmp, by bytes, and a string that starts the other one comes first
static LLVMValueRef str_order(Codegen *gen, LLVMValueRef a, LLVMValueRef b) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMValueRef a_len = LLVMBuildExtractValue(builder, a, 1, "");
    LLVMValueRef b_len = LLVMBuildExtractValue(builder, b, 1, "");
    LLVMValueRef a_shorter = LLVMBuildICmp(builder, LLVMIntSLT, a_len, b_len, "");
    LLVMValueRef shorter = LLVMBuildSelect(builder, a_shorter, a_len, b_len, "");

    LLVMValueRef args[] = {LLVMBuildExtractValue(builder, a, 0, ""), LLVMBuildExtractValue(builder, b, 0, ""), shorter};
    LLVMValueRef bytes = LLVMBuildCall2(builder, gen->memcmp_type, gen->memcmp_func, args, 3, "");
    bytes = LLVMBuildSExt(builder, bytes, i64, "");

    LLVMValueRef by_length = LLVMBuildSub(builder, a_len, b_len, "");
    LLVMValueRef same = LLVMBuildICmp(builder, LLVMIntEQ, bytes, LLVMConstInt(i64, 0, false), "");
    return LLVMBuildSelect(builder, same, by_length, bytes, "");
}

static LLVMValueRef compare(Codegen *gen, IrOp op, Type type, LLVMValueRef a, LLVMValueRef b) {
    LLVMBuilderRef builder = gen->builder;

    if ((type == TYPE_STR || type == TYPE_STRING) && (op == IR_EQ || op == IR_NE)) {
        LLVMValueRef equal = str_equal(gen, a, b);
        return op == IR_EQ ? equal : LLVMBuildNot(builder, equal, "");
    }
    if (type == TYPE_STR || type == TYPE_STRING) {
        a = str_order(gen, a, b);
        b = LLVMConstInt(LLVMInt64TypeInContext(gen->context), 0, false);
        type = TYPE_INT;
    }

    // an enum whose variants hold nothing is only its tag
    if (type_kind(type) == TYPE_KIND_ENUM) {
        a = LLVMBuildExtractValue(builder, a, 0, "");
        b = LLVMBuildExtractValue(builder, b, 0, "");
    }

    if (type_is_float(type)) {
        // une so nan != nan is true like everywhere else
        LLVMRealPredicate predicate =
            op == IR_EQ ? LLVMRealOEQ : op == IR_NE ? LLVMRealUNE :
            op == IR_LT ? LLVMRealOLT : op == IR_LE ? LLVMRealOLE :
            op == IR_GT ? LLVMRealOGT : LLVMRealOGE;
        return LLVMBuildFCmp(builder, predicate, a, b, "");
    }

    bool is_signed = type_is_signed(type);
    LLVMIntPredicate predicate =
        op == IR_EQ ? LLVMIntEQ : op == IR_NE ? LLVMIntNE :
        op == IR_LT ? (is_signed ? LLVMIntSLT : LLVMIntULT) :
        op == IR_LE ? (is_signed ? LLVMIntSLE : LLVMIntULE) :
        op == IR_GT ? (is_signed ? LLVMIntSGT : LLVMIntUGT) :
                      (is_signed ? LLVMIntSGE : LLVMIntUGE);
    return LLVMBuildICmp(builder, predicate, a, b, "");
}

// llvm leaves x / 0 and INT_MIN / -1 undefined, so both panic before the division runs
static void check_division(Codegen *gen, const IrInstr *instr, Type type, LLVMValueRef a, LLVMValueRef b) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef ty = LLVMTypeOf(a);

    emit_check(gen, instr, LLVMBuildICmp(builder, LLVMIntEQ, b, LLVMConstInt(ty, 0, false), ""), "division by zero");

    if (type_is_signed(type)) {
        uint64_t min = (uint64_t)1 << (type_bits(type) - 1);
        LLVMValueRef is_min = LLVMBuildICmp(builder, LLVMIntEQ, a, LLVMConstInt(ty, min, false), "");
        LLVMValueRef is_minus_one = LLVMBuildICmp(builder, LLVMIntEQ, b, LLVMConstAllOnes(ty), "");
        emit_check(gen, instr, LLVMBuildAnd(builder, is_min, is_minus_one, ""), "division overflow");
    }
}

static LLVMValueRef call_intrinsic(Codegen *gen, const char *name, LLVMTypeRef *types, size_t type_count,
                                   LLVMValueRef *args, unsigned arg_count);

// +, - and * panic when the result does not fit, the same as rust in debug builds
static LLVMValueRef checked(Codegen *gen, const IrInstr *instr, const char *name, LLVMValueRef a, LLVMValueRef b) {
    LLVMTypeRef ty = LLVMTypeOf(a);
    LLVMValueRef args[] = {a, b};
    LLVMValueRef pair = call_intrinsic(gen, name, &ty, 1, args, 2);

    emit_check(gen, instr, LLVMBuildExtractValue(gen->builder, pair, 1, ""), "integer overflow");
    return LLVMBuildExtractValue(gen->builder, pair, 0, "");
}

static LLVMValueRef arithmetic(Codegen *gen, const IrInstr *instr, IrOp op, Type type, LLVMValueRef a, LLVMValueRef b) {
    LLVMBuilderRef builder = gen->builder;

    if (type_is_float(type)) {
        switch (op) {
            case IR_ADD: return LLVMBuildFAdd(builder, a, b, "");
            case IR_SUB: return LLVMBuildFSub(builder, a, b, "");
            case IR_MUL: return LLVMBuildFMul(builder, a, b, "");
            case IR_DIV: return LLVMBuildFDiv(builder, a, b, "");
            default: return LLVMBuildFRem(builder, a, b, "");
        }
    }

    bool is_signed = type_is_signed(type);
    if (op == IR_DIV || op == IR_REM)
        check_division(gen, instr, type, a, b);

    // llvm makes shifting by the width or more poison, and a negative count is just as wrong
    if (op == IR_SHL || op == IR_SHR) {
        LLVMValueRef width = LLVMConstInt(LLVMTypeOf(b), type_bits(type), false);
        emit_check(gen, instr, LLVMBuildICmp(builder, LLVMIntUGE, b, width, ""), "shift by the width of the type or more");
    }

    switch (op) {
        case IR_WRAP_ADD: return LLVMBuildAdd(builder, a, b, "");
        case IR_WRAP_SUB: return LLVMBuildSub(builder, a, b, "");
        case IR_WRAP_MUL: return LLVMBuildMul(builder, a, b, "");
        case IR_AND: return LLVMBuildAnd(builder, a, b, "");
        case IR_OR: return LLVMBuildOr(builder, a, b, "");
        case IR_XOR: return LLVMBuildXor(builder, a, b, "");
        case IR_SHL: return LLVMBuildShl(builder, a, b, "");
        case IR_SHR: return is_signed ? LLVMBuildAShr(builder, a, b, "") : LLVMBuildLShr(builder, a, b, "");
        case IR_ADD: return checked(gen, instr, is_signed ? "llvm.sadd.with.overflow" : "llvm.uadd.with.overflow", a, b);
        case IR_SUB: return checked(gen, instr, is_signed ? "llvm.ssub.with.overflow" : "llvm.usub.with.overflow", a, b);
        case IR_MUL: return checked(gen, instr, is_signed ? "llvm.smul.with.overflow" : "llvm.umul.with.overflow", a, b);
        case IR_DIV: return is_signed ? LLVMBuildSDiv(builder, a, b, "") : LLVMBuildUDiv(builder, a, b, "");
        default: return is_signed ? LLVMBuildSRem(builder, a, b, "") : LLVMBuildURem(builder, a, b, "");
    }
}

// allocas go to the top of the entry block so a loop does not grow the stack
static LLVMValueRef entry_alloca(Codegen *gen, LLVMTypeRef type) {
    LLVMBasicBlockRef entry = LLVMGetEntryBasicBlock(gen->func);
    LLVMBuilderRef builder = LLVMCreateBuilderInContext(gen->context);
    LLVMValueRef first = LLVMGetFirstInstruction(entry);

    if (first)
        LLVMPositionBuilderBefore(builder, first);
    else
        LLVMPositionBuilderAtEnd(builder, entry);

    LLVMValueRef slot = LLVMBuildAlloca(builder, type, "");
    LLVMDisposeBuilder(builder);
    return slot;
}

static LLVMValueRef i32_const(Codegen *gen, uint32_t value) {
    return LLVMConstInt(LLVMInt32TypeInContext(gen->context), value, false);
}

// writes the utf-8 bytes of a char into a 4 byte buffer and returns the byte count
static LLVMValueRef emit_utf8(Codegen *gen, LLVMValueRef value, LLVMValueRef buffer) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i32 = LLVMInt32TypeInContext(gen->context);
    LLVMTypeRef i8 = LLVMInt8TypeInContext(gen->context);

    LLVMValueRef extra2 = LLVMBuildZExt(builder, LLVMBuildICmp(builder, LLVMIntUGE, value, i32_const(gen, 0x80), ""), i32, "");
    LLVMValueRef extra3 = LLVMBuildZExt(builder, LLVMBuildICmp(builder, LLVMIntUGE, value, i32_const(gen, 0x800), ""), i32, "");
    LLVMValueRef extra4 = LLVMBuildZExt(builder, LLVMBuildICmp(builder, LLVMIntUGE, value, i32_const(gen, 0x10000), ""), i32, "");
    LLVMValueRef length = LLVMBuildAdd(builder, i32_const(gen, 1),
        LLVMBuildAdd(builder, extra2, LLVMBuildAdd(builder, extra3, extra4, ""), ""), "");

    // byte 0 is a length prefix plus the highest bits
    LLVMValueRef prefix = LLVMBuildSelect(builder, LLVMBuildICmp(builder, LLVMIntEQ, length, i32_const(gen, 1), ""), i32_const(gen, 0),
        LLVMBuildSelect(builder, LLVMBuildICmp(builder, LLVMIntEQ, length, i32_const(gen, 2), ""), i32_const(gen, 0xC0),
        LLVMBuildSelect(builder, LLVMBuildICmp(builder, LLVMIntEQ, length, i32_const(gen, 3), ""), i32_const(gen, 0xE0), i32_const(gen, 0xF0), ""), ""), "");
    LLVMValueRef shift0 = LLVMBuildMul(builder, LLVMBuildSub(builder, length, i32_const(gen, 1), ""), i32_const(gen, 6), "");
    LLVMValueRef bytes[4];
    bytes[0] = LLVMBuildOr(builder, prefix, LLVMBuildLShr(builder, value, shift0, ""), "");

    // the other bytes carry six bits each, bytes past the length are never printed
    for (unsigned k = 1; k < 4; k++) {
        LLVMValueRef left = LLVMBuildSub(builder, length, i32_const(gen, 1 + k), "");
        LLVMValueRef positive = LLVMBuildICmp(builder, LLVMIntSGT, left, i32_const(gen, 0), "");
        LLVMValueRef shift = LLVMBuildSelect(builder, positive, LLVMBuildMul(builder, left, i32_const(gen, 6), ""), i32_const(gen, 0), "");
        LLVMValueRef bits = LLVMBuildAnd(builder, LLVMBuildLShr(builder, value, shift, ""), i32_const(gen, 0x3F), "");
        bytes[k] = LLVMBuildOr(builder, bits, i32_const(gen, 0x80), "");
    }

    for (unsigned k = 0; k < 4; k++) {
        LLVMValueRef index = LLVMConstInt(LLVMInt64TypeInContext(gen->context), k, false);
        LLVMValueRef ptr = LLVMBuildGEP2(builder, i8, buffer, &index, 1, "");
        LLVMBuildStore(builder, LLVMBuildTrunc(builder, bytes[k], i8, ""), ptr);
    }

    return length;
}

static void emit_panic(Codegen *gen, const IrInstr *instr, LLVMValueRef message, LLVMValueRef length) {
    LLVMValueRef args[] = {gen->source_name, i32_const(gen, instr->line), i32_const(gen, instr->column), message, length};
    LLVMBuildCall2(gen->builder, gen->panic_type, gen->panic_func, args, 5, "");
}

// the items pointer and the length of the vec at address vec
static void vec_parts(Codegen *gen, LLVMValueRef vec, LLVMValueRef *ptr, LLVMValueRef *length) {
    LLVMBuilderRef builder = gen->builder;
    *ptr = LLVMBuildLoad2(builder, LLVMPointerTypeInContext(gen->context, 0), LLVMBuildStructGEP2(builder, gen->vec_type, vec, 0, ""), "");
    *length = LLVMBuildLoad2(builder, LLVMInt64TypeInContext(gen->context), LLVMBuildStructGEP2(builder, gen->vec_type, vec, 1, ""), "");
}

// the first element and the length of an array address, a vec address or a slice
static Type sequence(Codegen *gen, Type type, LLVMValueRef value, LLVMValueRef *ptr, LLVMValueRef *length) {
    const TypeInfo *info = type_info(type);
    if (info->kind == TYPE_KIND_SLICE) {
        *ptr = LLVMBuildExtractValue(gen->builder, value, 0, "");
        *length = LLVMBuildExtractValue(gen->builder, value, 1, "");
        return info->elem;
    }

    if (type_kind(info->elem) == TYPE_KIND_VEC) {
        vec_parts(gen, value, ptr, length);
        return type_info(info->elem)->elem;
    }

    const TypeInfo *array = type_info(info->elem);
    *ptr = value;
    *length = LLVMConstInt(LLVMInt64TypeInContext(gen->context), array->length, false);
    return array->elem;
}

static void call_panic(Codegen *gen, LLVMTypeRef type, LLVMValueRef func, LLVMValueRef *args, unsigned count) {
    LLVMBuildCall2(gen->builder, type, func, args, count, "");
    LLVMBuildUnreachable(gen->builder);
}

// branches to a fresh panic block when failed is true and returns it, the builder goes on in the ok block
static LLVMBasicBlockRef split_on(Codegen *gen, LLVMValueRef failed) {
    LLVMBasicBlockRef panic_block = LLVMAppendBasicBlockInContext(gen->context, gen->func, "bounds");
    LLVMBasicBlockRef ok_block = LLVMAppendBasicBlockInContext(gen->context, gen->func, "ok");
    LLVMBuildCondBr(gen->builder, failed, panic_block, ok_block);
    LLVMPositionBuilderAtEnd(gen->builder, ok_block);
    return panic_block;
}

// the pointer to an element, after checking that the index is inside.
// a negative int looks huge when compared unsigned, so one compare covers both ends
static LLVMValueRef emit_index(Codegen *gen, const IrInstr *instr, LLVMValueRef base, LLVMValueRef index) {
    LLVMBuilderRef builder = gen->builder;
    LLVMValueRef ptr;
    LLVMValueRef length;
    Type elem = sequence(gen, instr->a.type, base, &ptr, &length);

    LLVMBasicBlockRef panic_block = split_on(gen, LLVMBuildICmp(builder, LLVMIntUGE, index, length, ""));
    LLVMBasicBlockRef ok_block = LLVMGetInsertBlock(builder);

    LLVMPositionBuilderAtEnd(builder, panic_block);
    LLVMValueRef args[] = {gen->source_name, i32_const(gen, instr->line), i32_const(gen, instr->column), index,
                           i32_const(gen, instr->b.type == TYPE_INT), length};
    call_panic(gen, gen->panic_index_type, gen->panic_index_func, args, 6);

    LLVMPositionBuilderAtEnd(builder, ok_block);
    return LLVMBuildGEP2(builder, llvm_type(gen, elem), ptr, &index, 1, "");
}

// start <= end <= length, compared unsigned for the same reason as emit_index
static LLVMValueRef emit_slice(Codegen *gen, const IrInstr *instr, LLVMValueRef base, LLVMValueRef start, LLVMValueRef end) {
    LLVMBuilderRef builder = gen->builder;
    LLVMValueRef ptr;
    LLVMValueRef length;
    Type elem = sequence(gen, instr->a.type, base, &ptr, &length);

    LLVMValueRef bad_start = LLVMBuildICmp(builder, LLVMIntUGT, start, end, "");
    LLVMValueRef bad_end = LLVMBuildICmp(builder, LLVMIntUGT, end, length, "");
    LLVMBasicBlockRef panic_block = split_on(gen, LLVMBuildOr(builder, bad_start, bad_end, ""));
    LLVMBasicBlockRef ok_block = LLVMGetInsertBlock(builder);

    LLVMPositionBuilderAtEnd(builder, panic_block);
    LLVMValueRef args[] = {gen->source_name, i32_const(gen, instr->line), i32_const(gen, instr->column),
                           start, i32_const(gen, instr->b.type == TYPE_INT),
                           end, i32_const(gen, instr->c.type == TYPE_INT), length};
    call_panic(gen, gen->panic_slice_type, gen->panic_slice_func, args, 8);

    LLVMPositionBuilderAtEnd(builder, ok_block);
    LLVMValueRef slice = LLVMGetPoison(gen->slice_type);
    slice = LLVMBuildInsertValue(builder, slice, LLVMBuildGEP2(builder, llvm_type(gen, elem), ptr, &start, 1, ""), 0, "");
    return LLVMBuildInsertValue(builder, slice, LLVMBuildSub(builder, end, start, ""), 1, "");
}

static LLVMTypeRef drop_type(Codegen *gen) {
    LLVMTypeRef ptr = LLVMPointerTypeInContext(gen->context, 0);
    return LLVMFunctionType(LLVMVoidTypeInContext(gen->context), &ptr, 1, false);
}

static LLVMValueRef drop_func(Codegen *gen, Type type);

static void call_drop(Codegen *gen, Type type, LLVMValueRef ptr) {
    LLVMValueRef func = drop_func(gen, type);
    if (func)
        LLVMBuildCall2(gen->builder, drop_type(gen), func, &ptr, 1, "");
}

// for each index in 0..count, the builder sits in the loop body with the index in *index
static LLVMBasicBlockRef loop_start(Codegen *gen, LLVMValueRef *index, LLVMBasicBlockRef *body) {
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMBasicBlockRef before = LLVMGetInsertBlock(gen->builder);
    *body = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.each");
    LLVMBasicBlockRef done = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.done");
    LLVMBuildBr(gen->builder, *body);

    LLVMPositionBuilderAtEnd(gen->builder, *body);
    *index = LLVMBuildPhi(gen->builder, i64, "");
    LLVMValueRef zero = LLVMConstInt(i64, 0, false);
    LLVMAddIncoming(*index, &zero, &before, 1);
    return done;
}

static void loop_end(Codegen *gen, uint64_t count, LLVMValueRef index, LLVMBasicBlockRef done) {
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMValueRef next = LLVMBuildAdd(gen->builder, index, LLVMConstInt(i64, 1, false), "");
    LLVMBasicBlockRef from = LLVMGetInsertBlock(gen->builder);
    LLVMAddIncoming(index, &next, &from, 1);
    LLVMBuildCondBr(gen->builder, LLVMBuildICmp(gen->builder, LLVMIntEQ, next, LLVMConstInt(i64, count, false), ""),
                    done, LLVMGetInstructionParent(index));
    LLVMPositionBuilderAtEnd(gen->builder, done);
}

// drops count items of type elem from data on, count is only known when the program runs
static void drop_items(Codegen *gen, Type elem, LLVMValueRef data, LLVMValueRef count) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMValueRef zero = LLVMConstInt(i64, 0, false);
    LLVMBasicBlockRef before = LLVMGetInsertBlock(builder);
    LLVMBasicBlockRef body = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.item");
    LLVMBasicBlockRef done = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.items");
    LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntEQ, count, zero, ""), done, body);

    LLVMPositionBuilderAtEnd(builder, body);
    LLVMValueRef index = LLVMBuildPhi(builder, i64, "");
    call_drop(gen, elem, LLVMBuildGEP2(builder, llvm_type(gen, elem), data, &index, 1, ""));
    LLVMValueRef next = LLVMBuildAdd(builder, index, LLVMConstInt(i64, 1, false), "");
    LLVMBasicBlockRef last = LLVMGetInsertBlock(builder);
    LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntEQ, next, count, ""), done, body);

    LLVMValueRef incoming[] = {zero, next};
    LLVMBasicBlockRef from[] = {before, last};
    LLVMAddIncoming(index, incoming, from, 2);
    LLVMPositionBuilderAtEnd(builder, done);
}

// a map entry is {used, key, value}, the runtime finds the key at byte 8
static LLVMTypeRef entry_type(Codegen *gen, const TypeInfo *map) {
    LLVMTypeRef fields[] = {LLVMInt64TypeInContext(gen->context), llvm_type(gen, map->key), llvm_type(gen, map->elem)};
    return LLVMStructTypeInContext(gen->context, fields, 3, false);
}

// drops the keys and values of every used entry, then the entries themselves
static void drop_map(Codegen *gen, const TypeInfo *info, LLVMValueRef map) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMValueRef entries;
    LLVMValueRef ignored;
    vec_parts(gen, map, &entries, &ignored);
    LLVMValueRef cap = LLVMBuildLoad2(builder, i64, LLVMBuildStructGEP2(builder, gen->vec_type, map, 2, ""), "");

    if (type_owned(info->key) || type_owned(info->elem)) {
        LLVMTypeRef entry = entry_type(gen, info);
        LLVMValueRef zero = LLVMConstInt(i64, 0, false);
        LLVMBasicBlockRef before = LLVMGetInsertBlock(builder);
        LLVMBasicBlockRef body = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.entry");
        LLVMBasicBlockRef used = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.used");
        LLVMBasicBlockRef step = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.step");
        LLVMBasicBlockRef done = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.entries");
        LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntEQ, cap, zero, ""), done, body);

        LLVMPositionBuilderAtEnd(builder, body);
        LLVMValueRef index = LLVMBuildPhi(builder, i64, "");
        LLVMValueRef at = LLVMBuildGEP2(builder, entry, entries, &index, 1, "");
        LLVMValueRef flag = LLVMBuildLoad2(builder, i64, LLVMBuildStructGEP2(builder, entry, at, 0, ""), "");
        LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntNE, flag, zero, ""), used, step);

        LLVMPositionBuilderAtEnd(builder, used);
        if (type_owned(info->key))
            call_drop(gen, info->key, LLVMBuildStructGEP2(builder, entry, at, 1, ""));
        if (type_owned(info->elem))
            call_drop(gen, info->elem, LLVMBuildStructGEP2(builder, entry, at, 2, ""));
        LLVMBuildBr(builder, step);

        LLVMPositionBuilderAtEnd(builder, step);
        LLVMValueRef next = LLVMBuildAdd(builder, index, LLVMConstInt(i64, 1, false), "");
        LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntEQ, next, cap, ""), done, body);
        LLVMValueRef incoming[] = {zero, next};
        LLVMBasicBlockRef from[] = {before, step};
        LLVMAddIncoming(index, incoming, from, 2);
        LLVMPositionBuilderAtEnd(builder, done);
    }

    LLVMBuildCall2(builder, gen->free_type, gen->free_func, &entries, 1, "");
}

// frees everything the value at ptr owns, by kind
static void emit_drop_body(Codegen *gen, Type type, LLVMValueRef ptr) {
    LLVMBuilderRef builder = gen->builder;
    const TypeInfo *info = type_info(type);
    LLVMTypeRef llvm = llvm_type(gen, type);

    // an empty String has a null ptr, which free takes fine
    if (type == TYPE_STRING) {
        LLVMValueRef bytes = LLVMBuildLoad2(builder, LLVMPointerTypeInContext(gen->context, 0), ptr, "");
        LLVMBuildCall2(builder, gen->free_type, gen->free_func, &bytes, 1, "");
        return;
    }

    switch (info->kind) {
        case TYPE_KIND_BOX: {
            // an all zero box comes from a global that was never set, it owns nothing
            LLVMValueRef inner = LLVMBuildLoad2(builder, LLVMPointerTypeInContext(gen->context, 0), ptr, "");
            LLVMBasicBlockRef some = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.box");
            LLVMBasicBlockRef done = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.done");
            LLVMBuildCondBr(builder, LLVMBuildIsNull(builder, inner, ""), done, some);

            LLVMPositionBuilderAtEnd(builder, some);
            if (type_owned(info->elem))
                call_drop(gen, info->elem, inner);
            LLVMBuildCall2(builder, gen->free_type, gen->free_func, &inner, 1, "");
            LLVMBuildBr(builder, done);
            LLVMPositionBuilderAtEnd(builder, done);
            break;
        }

        case TYPE_KIND_ARRAY: {
            if (info->length == 0)
                break;
            LLVMValueRef index;
            LLVMBasicBlockRef body;
            LLVMBasicBlockRef done = loop_start(gen, &index, &body);
            LLVMValueRef indices[] = {LLVMConstInt(LLVMInt64TypeInContext(gen->context), 0, false), index};
            call_drop(gen, info->elem, LLVMBuildGEP2(builder, llvm, ptr, indices, 2, ""));
            loop_end(gen, info->length, index, done);
            break;
        }

        case TYPE_KIND_VEC: {
            LLVMValueRef data;
            LLVMValueRef length;
            vec_parts(gen, ptr, &data, &length);
            if (type_owned(info->elem))
                drop_items(gen, info->elem, data, length);
            LLVMBuildCall2(builder, gen->free_type, gen->free_func, &data, 1, "");
            break;
        }

        case TYPE_KIND_MAP:
            drop_map(gen, info, ptr);
            break;

        case TYPE_KIND_STRUCT:
            for (size_t i = 0; i < info->field_count; i++) {
                if (type_owned(info->field_types[i]))
                    call_drop(gen, info->field_types[i], LLVMBuildStructGEP2(builder, llvm, ptr, (unsigned)i, ""));
            }
            break;

        // only the fields of the variant the tag names hold anything
        case TYPE_KIND_ENUM: {
            LLVMValueRef tag = LLVMBuildLoad2(builder, LLVMInt64TypeInContext(gen->context),
                                              LLVMBuildStructGEP2(builder, llvm, ptr, 0, ""), "");
            for (size_t v = 0; v < info->variant_count; v++) {
                bool owns = false;
                for (uint32_t f = 0; f < info->variant_sizes[v]; f++)
                    owns = owns || type_owned(info->field_types[info->variant_starts[v] + f]);
                if (!owns)
                    continue;

                LLVMBasicBlockRef here = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.variant");
                LLVMBasicBlockRef next = LLVMAppendBasicBlockInContext(gen->context, gen->func, "drop.next");
                LLVMValueRef is_this = LLVMBuildICmp(builder, LLVMIntEQ, tag,
                                                     LLVMConstInt(LLVMInt64TypeInContext(gen->context), v, false), "");
                LLVMBuildCondBr(builder, is_this, here, next);

                LLVMPositionBuilderAtEnd(builder, here);
                for (uint32_t f = 0; f < info->variant_sizes[v]; f++) {
                    uint32_t field = info->variant_starts[v] + f;
                    if (type_owned(info->field_types[field]))
                        call_drop(gen, info->field_types[field], LLVMBuildStructGEP2(builder, llvm, ptr, field + 1, ""));
                }
                LLVMBuildBr(builder, next);
                LLVMPositionBuilderAtEnd(builder, next);
            }
            break;
        }

        default:
            break;
    }
}

// the function goes into the cache before its body is made, so a type that drops itself through a box calls it
static LLVMValueRef drop_func(Codegen *gen, Type type) {
    for (size_t i = 0; i < gen->drop_count; i++) {
        if (gen->drop_types[i] == type)
            return gen->drop_funcs[i];
    }

    if (gen->drop_count == gen->drop_capacity) {
        size_t new_cap = gen->drop_capacity == 0 ? 8 : gen->drop_capacity * 2;
        Type *types = realloc(gen->drop_types, new_cap * sizeof(Type));
        if (types)
            gen->drop_types = types;
        LLVMValueRef *funcs = realloc(gen->drop_funcs, new_cap * sizeof(LLVMValueRef));
        if (funcs)
            gen->drop_funcs = funcs;
        if (!types || !funcs)
            return NULL;
        gen->drop_capacity = new_cap;
    }

    LLVMValueRef func = LLVMAddFunction(gen->module, "nili.drop", drop_type(gen));
    LLVMSetLinkage(func, LLVMInternalLinkage);
    gen->drop_types[gen->drop_count] = type;
    gen->drop_funcs[gen->drop_count++] = func;

    // the body is made with its own builder, the function being emitted keeps its place
    LLVMBuilderRef saved_builder = gen->builder;
    LLVMValueRef saved_func = gen->func;
    gen->builder = LLVMCreateBuilderInContext(gen->context);
    gen->func = func;

    LLVMPositionBuilderAtEnd(gen->builder, LLVMAppendBasicBlockInContext(gen->context, func, ""));
    emit_drop_body(gen, type, LLVMGetParam(func, 0));
    LLVMBuildRetVoid(gen->builder);

    LLVMDisposeBuilder(gen->builder);
    gen->builder = saved_builder;
    gen->func = saved_func;
    return func;
}

// malloc never fails quietly, running out of memory panics where the box was made
static LLVMValueRef emit_box(Codegen *gen, const IrInstr *instr, LLVMValueRef value) {
    LLVMTypeRef type = llvm_type(gen, instr->a.type);
    LLVMValueRef size = LLVMSizeOf(type);
    LLVMValueRef ptr = LLVMBuildCall2(gen->builder, gen->malloc_type, gen->malloc_func, &size, 1, "");
    emit_check(gen, instr, LLVMBuildIsNull(gen->builder, ptr, ""), "out of memory");
    LLVMBuildStore(gen->builder, value, ptr);
    return ptr;
}

// a c runtime function, declared the first time it is used with the types of its arguments
static LLVMValueRef call_runtime(Codegen *gen, const char *name, LLVMTypeRef result, LLVMValueRef *args,
                                 unsigned count) {
    LLVMTypeRef types[16];
    for (unsigned i = 0; i < count; i++)
        types[i] = LLVMTypeOf(args[i]);

    LLVMTypeRef type = LLVMFunctionType(result, types, count, false);
    LLVMValueRef func = LLVMGetNamedFunction(gen->module, name);
    if (!func)
        func = LLVMAddFunction(gen->module, name, type);
    return LLVMBuildCall2(gen->builder, type, func, args, count, "");
}

// true when the vec at address vec holds an item equal to value, one compare per item
static LLVMValueRef vec_contains(Codegen *gen, Type elem, LLVMValueRef vec, LLVMValueRef value) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMTypeRef i1 = LLVMInt1TypeInContext(gen->context);
    LLVMValueRef zero = LLVMConstInt(i64, 0, false);
    LLVMValueRef data;
    LLVMValueRef length;
    vec_parts(gen, vec, &data, &length);

    LLVMBasicBlockRef before = LLVMGetInsertBlock(builder);
    LLVMBasicBlockRef loop = LLVMAppendBasicBlockInContext(gen->context, gen->func, "contains");
    LLVMBasicBlockRef step = LLVMAppendBasicBlockInContext(gen->context, gen->func, "contains.next");
    LLVMBasicBlockRef done = LLVMAppendBasicBlockInContext(gen->context, gen->func, "contains.done");
    LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntEQ, length, zero, ""), done, loop);

    LLVMPositionBuilderAtEnd(builder, loop);
    LLVMValueRef index = LLVMBuildPhi(builder, i64, "");
    LLVMValueRef item = LLVMBuildLoad2(builder, llvm_type(gen, elem), LLVMBuildGEP2(builder, llvm_type(gen, elem), data, &index, 1, ""), "");
    LLVMValueRef equal = compare(gen, IR_EQ, elem, item, value);
    LLVMBasicBlockRef found = LLVMGetInsertBlock(builder);
    LLVMBuildCondBr(builder, equal, done, step);

    LLVMPositionBuilderAtEnd(builder, step);
    LLVMValueRef next = LLVMBuildAdd(builder, index, LLVMConstInt(i64, 1, false), "");
    LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntEQ, next, length, ""), done, loop);

    LLVMValueRef indices[] = {zero, next};
    LLVMBasicBlockRef index_from[] = {before, step};
    LLVMAddIncoming(index, indices, index_from, 2);

    LLVMPositionBuilderAtEnd(builder, done);
    LLVMValueRef result = LLVMBuildPhi(builder, i1, "");
    LLVMValueRef results[] = {LLVMConstInt(i1, 0, false), LLVMConstInt(i1, 1, false), LLVMConstInt(i1, 0, false)};
    LLVMBasicBlockRef result_from[] = {before, found, step};
    LLVMAddIncoming(result, results, result_from, 3);
    return result;
}

// the vec ops, the runtime moves the bytes and the items are stored and loaded here
static bool emit_vec(Codegen *gen, const IrInstr *instr, LLVMValueRef a, LLVMValueRef b, LLVMValueRef *out) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMTypeRef ptr = LLVMPointerTypeInContext(gen->context, 0);
    LLVMTypeRef void_type = LLVMVoidTypeInContext(gen->context);
    Type vec = instr->op == IR_VEC_FROM ? instr->dst.type : type_info(instr->a.type)->elem;
    Type elem = type_info(vec)->elem;
    LLVMTypeRef item = llvm_type(gen, elem);
    LLVMValueRef size = LLVMSizeOf(item);
    LLVMValueRef file = gen->source_name;
    LLVMValueRef line = i32_const(gen, instr->line);
    LLVMValueRef column = i32_const(gen, instr->column);
    LLVMValueRef is_signed = LLVMConstInt(i64, instr->b.type == TYPE_INT, false);

    switch (instr->op) {
        case IR_VEC_PUSH: {
            LLVMValueRef args[] = {file, line, column, a, size};
            LLVMBuildStore(builder, b, call_runtime(gen, "nili_vec_push", ptr, args, 5));
            return true;
        }

        case IR_VEC_POP: {
            LLVMValueRef slot = entry_alloca(gen, item);
            LLVMBuildStore(builder, LLVMConstNull(item), slot);
            LLVMValueRef args[] = {a, size, slot};
            LLVMValueRef got = call_runtime(gen, "nili_vec_pop", i64, args, 3);

            LLVMTypeRef option = llvm_type(gen, instr->dst.type);
            LLVMValueRef some = LLVMBuildInsertValue(builder, LLVMGetPoison(option), LLVMConstInt(i64, 1, false), 0, "");
            some = LLVMBuildInsertValue(builder, some, LLVMBuildLoad2(builder, item, slot, ""), 1, "");
            LLVMValueRef has = LLVMBuildICmp(builder, LLVMIntNE, got, LLVMConstInt(i64, 0, false), "");
            *out = LLVMBuildSelect(builder, has, some, LLVMConstNull(option), "");
            return true;
        }

        case IR_VEC_INSERT: {
            LLVMValueRef value;
            if (!operand(gen, instr->c, &value))
                return false;
            LLVMValueRef args[] = {file, line, column, a, size, b, is_signed};
            LLVMBuildStore(builder, value, call_runtime(gen, "nili_vec_insert", ptr, args, 7));
            return true;
        }

        case IR_VEC_REMOVE: {
            LLVMValueRef slot = entry_alloca(gen, item);
            LLVMValueRef args[] = {file, line, column, a, size, b, is_signed, slot};
            call_runtime(gen, "nili_vec_remove", void_type, args, 8);
            *out = LLVMBuildLoad2(builder, item, slot, "");
            return true;
        }

        case IR_VEC_CLEAR: {
            LLVMValueRef data;
            LLVMValueRef length;
            vec_parts(gen, a, &data, &length);
            if (type_owned(elem))
                drop_items(gen, elem, data, length);
            LLVMBuildStore(builder, LLVMConstInt(i64, 0, false), LLVMBuildStructGEP2(builder, gen->vec_type, a, 1, ""));
            return true;
        }

        case IR_VEC_CONTAINS:
            *out = vec_contains(gen, elem, a, b);
            return true;

        // from copies an array value, clone the items of another vec
        case IR_VEC_FROM:
        case IR_VEC_CLONE: {
            LLVMValueRef data;
            LLVMValueRef length;
            if (instr->op == IR_VEC_FROM) {
                data = entry_alloca(gen, LLVMTypeOf(a));
                LLVMBuildStore(builder, a, data);
                length = LLVMConstInt(i64, type_info(instr->a.type)->length, false);
            } else {
                vec_parts(gen, a, &data, &length);
            }

            LLVMValueRef result = entry_alloca(gen, gen->vec_type);
            LLVMValueRef args[] = {file, line, column, result, data, length, size};
            call_runtime(gen, "nili_vec_copy", void_type, args, 7);
            *out = LLVMBuildLoad2(builder, gen->vec_type, result, "");
            return true;
        }

        default:
            return fail(gen, "not a vec op");
    }
}

// the bytes the runtime hashes for a key: the text of a string, or the key itself in a stack slot
static void key_bytes(Codegen *gen, Type key, LLVMValueRef value, LLVMValueRef *data, LLVMValueRef *length) {
    if (key == TYPE_STRING || key == TYPE_STR) {
        *data = LLVMBuildExtractValue(gen->builder, value, 0, "");
        *length = LLVMBuildExtractValue(gen->builder, value, 1, "");
        return;
    }
    *data = entry_alloca(gen, llvm_type(gen, key));
    LLVMBuildStore(gen->builder, value, *data);
    *length = LLVMSizeOf(llvm_type(gen, key));
}

// Some(value) or None from an entry pointer that may be null, the value is only read when it is there
static LLVMValueRef entry_option(Codegen *gen, LLVMTypeRef entry, LLVMValueRef found, Type option, Type value) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMTypeRef type = llvm_type(gen, option);
    LLVMValueRef slot = entry_alloca(gen, type);
    LLVMBuildStore(builder, LLVMConstNull(type), slot);

    LLVMBasicBlockRef some = LLVMAppendBasicBlockInContext(gen->context, gen->func, "map.some");
    LLVMBasicBlockRef done = LLVMAppendBasicBlockInContext(gen->context, gen->func, "map.done");
    LLVMBuildCondBr(builder, LLVMBuildIsNull(builder, found, ""), done, some);

    LLVMPositionBuilderAtEnd(builder, some);
    LLVMValueRef inside = LLVMBuildLoad2(builder, llvm_type(gen, value), LLVMBuildStructGEP2(builder, entry, found, 2, ""), "");
    LLVMValueRef made = LLVMBuildInsertValue(builder, LLVMGetPoison(type), LLVMConstInt(i64, 1, false), 0, "");
    LLVMBuildStore(builder, LLVMBuildInsertValue(builder, made, inside, 1, ""), slot);
    LLVMBuildBr(builder, done);

    LLVMPositionBuilderAtEnd(builder, done);
    return LLVMBuildLoad2(builder, type, slot, "");
}

// the map ops, the runtime finds the entries and the keys and values are stored and loaded here
static bool emit_map(Codegen *gen, const IrInstr *instr, LLVMValueRef a, LLVMValueRef b, LLVMValueRef *out) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMTypeRef ptr = LLVMPointerTypeInContext(gen->context, 0);
    const TypeInfo *info = type_info(type_info(instr->a.type)->elem);
    LLVMTypeRef entry = entry_type(gen, info);
    LLVMValueRef size = LLVMSizeOf(entry);
    LLVMValueRef kind = LLVMConstInt(i64, info->key == TYPE_STRING ? 1 : info->key == TYPE_STR ? 2 : 0, false);
    LLVMValueRef key_size = LLVMSizeOf(llvm_type(gen, info->key));
    LLVMValueRef file = gen->source_name;
    LLVMValueRef line = i32_const(gen, instr->line);
    LLVMValueRef column = i32_const(gen, instr->column);

    LLVMValueRef data = NULL;
    LLVMValueRef length = NULL;
    if (instr->b.kind != IR_OPERAND_NONE)
        key_bytes(gen, info->key, b, &data, &length);

    switch (instr->op) {
        // a new key goes into a fresh entry, an old entry keeps its key and lets go of the new one and the old value
        case IR_MAP_INSERT: {
            LLVMValueRef value;
            if (!operand(gen, instr->c, &value))
                return false;
            LLVMValueRef fresh = entry_alloca(gen, i64);
            LLVMValueRef args[] = {file, line, column, a, size, kind, key_size, data, length, fresh};
            LLVMValueRef at = call_runtime(gen, "nili_map_slot", ptr, args, 10);

            LLVMBasicBlockRef put_key = LLVMAppendBasicBlockInContext(gen->context, gen->func, "map.new");
            LLVMBasicBlockRef replace = LLVMAppendBasicBlockInContext(gen->context, gen->func, "map.old");
            LLVMBasicBlockRef store = LLVMAppendBasicBlockInContext(gen->context, gen->func, "map.store");
            LLVMValueRef is_fresh = LLVMBuildICmp(builder, LLVMIntNE, LLVMBuildLoad2(builder, i64, fresh, ""),
                                                  LLVMConstInt(i64, 0, false), "");
            LLVMBuildCondBr(builder, is_fresh, put_key, replace);

            LLVMPositionBuilderAtEnd(builder, put_key);
            LLVMBuildStore(builder, b, LLVMBuildStructGEP2(builder, entry, at, 1, ""));
            LLVMBuildBr(builder, store);

            LLVMPositionBuilderAtEnd(builder, replace);
            if (type_owned(info->key)) {
                LLVMValueRef spare = entry_alloca(gen, llvm_type(gen, info->key));
                LLVMBuildStore(builder, b, spare);
                call_drop(gen, info->key, spare);
            }
            if (type_owned(info->elem))
                call_drop(gen, info->elem, LLVMBuildStructGEP2(builder, entry, at, 2, ""));
            LLVMBuildBr(builder, store);

            LLVMPositionBuilderAtEnd(builder, store);
            LLVMBuildStore(builder, value, LLVMBuildStructGEP2(builder, entry, at, 2, ""));
            return true;
        }

        case IR_MAP_GET:
        case IR_MAP_CONTAINS:
        case IR_MAP_AT: {
            LLVMValueRef args[] = {a, size, kind, key_size, data, length};
            LLVMValueRef found = call_runtime(gen, "nili_map_find", ptr, args, 6);
            if (instr->op == IR_MAP_CONTAINS) {
                *out = LLVMBuildIsNotNull(builder, found, "");
            } else if (instr->op == IR_MAP_GET) {
                *out = entry_option(gen, entry, found, instr->dst.type, info->elem);
            } else {
                emit_check(gen, instr, LLVMBuildIsNull(builder, found, ""), "key not found in map");
                *out = LLVMBuildStructGEP2(gen->builder, entry, found, 2, "");
            }
            return true;
        }

        // the removed entry lands in a zeroed slot, so dropping its key is fine even when nothing was there
        case IR_MAP_REMOVE: {
            LLVMValueRef slot = entry_alloca(gen, entry);
            LLVMBuildStore(builder, LLVMConstNull(entry), slot);
            LLVMValueRef args[] = {a, size, kind, key_size, data, length, slot};
            LLVMValueRef got = call_runtime(gen, "nili_map_remove", i64, args, 7);
            if (type_owned(info->key))
                call_drop(gen, info->key, LLVMBuildStructGEP2(builder, entry, slot, 1, ""));

            LLVMTypeRef option = llvm_type(gen, instr->dst.type);
            LLVMValueRef inside = LLVMBuildLoad2(builder, llvm_type(gen, info->elem), LLVMBuildStructGEP2(builder, entry, slot, 2, ""), "");
            LLVMValueRef some = LLVMBuildInsertValue(builder, LLVMGetPoison(option), LLVMConstInt(i64, 1, false), 0, "");
            some = LLVMBuildInsertValue(builder, some, inside, 1, "");
            LLVMValueRef has = LLVMBuildICmp(builder, LLVMIntNE, got, LLVMConstInt(i64, 0, false), "");
            *out = LLVMBuildSelect(builder, has, some, LLVMConstNull(option), "");
            return true;
        }

        case IR_MAP_KEYS: {
            LLVMValueRef result = entry_alloca(gen, gen->vec_type);
            LLVMValueRef args[] = {file, line, column, result, a, size, kind, key_size};
            call_runtime(gen, "nili_map_keys", LLVMVoidTypeInContext(gen->context), args, 8);
            *out = LLVMBuildLoad2(builder, gen->vec_type, result, "");
            return true;
        }

        case IR_MAP_CLEAR:
            drop_map(gen, info, a);
            LLVMBuildStore(builder, LLVMConstNull(gen->vec_type), a);
            return true;

        default:
            return fail(gen, "not a map op");
    }
}

// arrays and structs, item i goes to position i
static bool emit_aggregate(Codegen *gen, const IrInstr *instr, LLVMValueRef *out) {
    LLVMValueRef array = LLVMGetPoison(llvm_type(gen, instr->dst.type));
    for (size_t i = 0; i < instr->arg_count; i++) {
        LLVMValueRef item;
        if (!operand(gen, instr->args[i], &item))
            return false;
        array = LLVMBuildInsertValue(gen->builder, array, item, (unsigned)i, "");
    }

    *out = array;
    return true;
}

// a loop stores the value into a stack array, so [0; 100000] does not become 100000 instructions
static LLVMValueRef emit_fill(Codegen *gen, const IrInstr *instr, LLVMValueRef value) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    LLVMTypeRef type = llvm_type(gen, instr->dst.type);
    uint64_t length = type_info(instr->dst.type)->length;

    if (length == 0)
        return LLVMConstNull(type);

    LLVMValueRef buffer = entry_alloca(gen, type);
    LLVMBasicBlockRef before = LLVMGetInsertBlock(builder);
    LLVMBasicBlockRef loop = LLVMAppendBasicBlockInContext(gen->context, gen->func, "fill");
    LLVMBasicBlockRef done = LLVMAppendBasicBlockInContext(gen->context, gen->func, "filled");
    LLVMBuildBr(builder, loop);

    LLVMPositionBuilderAtEnd(builder, loop);
    LLVMValueRef counter = LLVMBuildPhi(builder, i64, "");
    LLVMValueRef indices[] = {LLVMConstInt(i64, 0, false), counter};
    LLVMBuildStore(builder, value, LLVMBuildGEP2(builder, type, buffer, indices, 2, ""));
    LLVMValueRef next = LLVMBuildAdd(builder, counter, LLVMConstInt(i64, 1, false), "");
    LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntEQ, next, LLVMConstInt(i64, length, false), ""), done, loop);

    LLVMValueRef incoming[] = {LLVMConstInt(i64, 0, false), next};
    LLVMBasicBlockRef from[] = {before, loop};
    LLVMAddIncoming(counter, incoming, from, 2);

    LLVMPositionBuilderAtEnd(builder, done);
    return LLVMBuildLoad2(builder, type, buffer, "");
}

// panics with message when failed is true, then goes on in a fresh block
static void emit_check(Codegen *gen, const IrInstr *instr, LLVMValueRef failed, const char *message) {
    LLVMBasicBlockRef panic_block = LLVMAppendBasicBlockInContext(gen->context, gen->func, "panic");
    LLVMBasicBlockRef ok_block = LLVMAppendBasicBlockInContext(gen->context, gen->func, "ok");
    LLVMBuildCondBr(gen->builder, failed, panic_block, ok_block);

    LLVMPositionBuilderAtEnd(gen->builder, panic_block);
    LLVMValueRef length = LLVMConstInt(LLVMInt64TypeInContext(gen->context), strlen(message), false);
    emit_panic(gen, instr, const_cstr(gen, message), length);
    LLVMBuildUnreachable(gen->builder);

    LLVMPositionBuilderAtEnd(gen->builder, ok_block);
}

static LLVMValueRef call_intrinsic(Codegen *gen, const char *name, LLVMTypeRef *types, size_t type_count,
                                   LLVMValueRef *args, unsigned arg_count) {
    unsigned id = LLVMLookupIntrinsicID(name, strlen(name));
    LLVMValueRef func = LLVMGetIntrinsicDeclaration(gen->module, id, types, type_count);
    LLVMTypeRef func_type = LLVMIntrinsicGetType(gen->context, id, types, type_count);
    return LLVMBuildCall2(gen->builder, func_type, func, args, arg_count, "");
}

// ints keep their low bits or extend by their sign, float -> int saturates and nan becomes 0, like rust's `as`
static LLVMValueRef convert(Codegen *gen, const IrInstr *instr, Type from, Type to, LLVMValueRef value) {
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef target = llvm_type(gen, to);
    bool from_signed = type_is_signed(from);

    if (type_kind(from) == TYPE_KIND_PTR)
        return LLVMBuildPtrToInt(builder, value, target, "");
    if (type_kind(to) == TYPE_KIND_PTR)
        return LLVMBuildIntToPtr(builder, value, target, "");

    // a char must be a unicode scalar, the unsigned compare also catches negative ints
    if (to == TYPE_CHAR) {
        LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
        value = LLVMBuildIntCast2(builder, value, i64, from_signed, "");
        LLVMValueRef too_big = LLVMBuildICmp(builder, LLVMIntUGT, value, LLVMConstInt(i64, 0x10FFFF, false), "");
        LLVMValueRef offset = LLVMBuildSub(builder, value, LLVMConstInt(i64, 0xD800, false), "");
        LLVMValueRef surrogate = LLVMBuildICmp(builder, LLVMIntULT, offset, LLVMConstInt(i64, 0x800, false), "");
        emit_check(gen, instr, LLVMBuildOr(builder, too_big, surrogate, ""), "invalid char value");
        return LLVMBuildTrunc(builder, value, target, "");
    }

    if (type_is_float(to)) {
        if (type_is_float(from))
            return LLVMBuildFPCast(builder, value, target, "");
        if (from_signed)
            return LLVMBuildSIToFP(builder, value, target, "");
        return LLVMBuildUIToFP(builder, value, target, "");
    }

    if (type_is_float(from)) {
        LLVMTypeRef types[] = {target, llvm_type(gen, from)};
        const char *name = type_is_signed(to) ? "llvm.fptosi.sat" : "llvm.fptoui.sat";
        return call_intrinsic(gen, name, types, 2, &value, 1);
    }

    return LLVMBuildIntCast2(builder, value, target, from_signed, "");
}

// print writes its arguments separated by spaces and ends the line, like one printf call
// a freestanding build has the runtime core and nothing that needs an os
static bool needs_os(Codegen *gen, const IrInstr *instr, const char *what) {
    place_error(gen, instr);
    return fail(gen, "%s needs an os, which a freestanding build does not have", what);
}

static bool emit_print(Codegen *gen, const IrInstr *instr) {
    if (gen->freestanding)
        return needs_os(gen, instr, "print");
    LLVMBuilderRef builder = gen->builder;
    size_t max_args = 1 + instr->arg_count * 2;
    LLVMValueRef *args = calloc(max_args, sizeof(LLVMValueRef));
    char *format = malloc(instr->arg_count * 6 + 2);
    if (!args || !format) {
        free(args);
        free(format);
        return fail(gen, "out of memory");
    }

    size_t arg_count = 1;
    format[0] = '\0';
    bool ok = true;

    for (size_t i = 0; ok && i < instr->arg_count; i++) {
        LLVMValueRef value;
        if (!operand(gen, instr->args[i], &value)) {
            ok = false;
            break;
        }

        if (i > 0)
            strcat(format, " ");

        // sized numbers print through their 64 bit kin
        Type type = instr->args[i].type;
        if (type_is_float(type) && type != TYPE_FLOAT) {
            value = LLVMBuildFPExt(builder, value, llvm_type(gen, TYPE_FLOAT), "");
            type = TYPE_FLOAT;
        } else if (type_is_integer(type) && type_bits(type) < 64) {
            value = LLVMBuildIntCast2(builder, value, llvm_type(gen, TYPE_INT), type_is_signed(type), "");
            type = type_is_signed(type) ? TYPE_INT : TYPE_UINT;
        }

        switch (type) {
            case TYPE_INT:
                strcat(format, "%lld");
                args[arg_count++] = value;
                break;
            case TYPE_UINT:
                strcat(format, "%llu");
                args[arg_count++] = value;
                break;
            case TYPE_FLOAT: {
                strcat(format, "%.*s");
                LLVMValueRef buffer = entry_alloca(gen, LLVMArrayType2(LLVMInt8TypeInContext(gen->context), 32));
                LLVMValueRef format_args[] = {buffer, value};
                LLVMValueRef length = LLVMBuildCall2(builder, gen->format_float_type, gen->format_float_func,
                                                     format_args, 2, "");
                args[arg_count++] = LLVMBuildTrunc(builder, length, LLVMInt32TypeInContext(gen->context), "");
                args[arg_count++] = buffer;
                break;
            }
            case TYPE_BOOL:
                strcat(format, "%s");
                args[arg_count++] = LLVMBuildSelect(builder, value, const_cstr(gen, "true"), const_cstr(gen, "false"), "");
                break;
            case TYPE_STR:
            case TYPE_STRING: {
                // shortcut: %.*s takes an int length, strings over 2gb get cut
                strcat(format, "%.*s");
                LLVMValueRef length = LLVMBuildExtractValue(builder, value, 1, "");
                args[arg_count++] = LLVMBuildTrunc(builder, length, LLVMInt32TypeInContext(gen->context), "");
                args[arg_count++] = LLVMBuildExtractValue(builder, value, 0, "");
                break;
            }
            case TYPE_CHAR: {
                strcat(format, "%.*s");
                LLVMValueRef buffer = entry_alloca(gen, LLVMArrayType2(LLVMInt8TypeInContext(gen->context), 4));
                args[arg_count++] = emit_utf8(gen, value, buffer);
                args[arg_count++] = buffer;
                break;
            }
            default:
                ok = fail(gen, "printing %s is not supported yet", type_name(instr->args[i].type));
                break;
        }
    }

    if (ok) {
        strcat(format, "\n");
        args[0] = const_cstr(gen, format);
        LLVMBuildCall2(builder, gen->printf_type, gen->printf_func, args, (unsigned)arg_count, "");
    }

    free(args);
    free(format);
    return ok;
}

// runtime functions take the position, then an out pointer for anything bigger than a number, then the
// arguments. text goes as ptr and len, because passing c structs by value depends on the platform
static bool emit_runtime(Codegen *gen, const IrInstr *instr) {
    // what the core has is declared by now, the rest is io
    if (gen->freestanding && !LLVMGetNamedFunction(gen->module, instr->runtime))
        return needs_os(gen, instr, instr->runtime + 5);
    LLVMBuilderRef builder = gen->builder;
    LLVMTypeRef i64 = LLVMInt64TypeInContext(gen->context);
    Type dst = instr->dst.type;
    bool makes_string = dst != TYPE_VOID && (dst == TYPE_STRING || type_kind(dst) != TYPE_KIND_BASIC);

    size_t max = 4 + 2 * instr->arg_count;
    LLVMValueRef *args = calloc(max, sizeof(LLVMValueRef));
    LLVMTypeRef *types = calloc(max, sizeof(LLVMTypeRef));
    if (!args || !types) {
        free(args);
        free(types);
        return fail(gen, "out of memory");
    }

    unsigned count = 0;
    args[count++] = gen->source_name;
    args[count++] = i32_const(gen, instr->line);
    args[count++] = i32_const(gen, instr->column);
    LLVMValueRef out = makes_string ? entry_alloca(gen, llvm_type(gen, dst)) : NULL;
    if (out)
        args[count++] = out;

    bool ok = true;
    for (size_t i = 0; ok && i < instr->arg_count; i++) {
        LLVMValueRef value;
        ok = operand(gen, instr->args[i], &value);
        Type type = instr->args[i].type;
        if (ok && (type == TYPE_STR || type == TYPE_STRING)) {
            args[count++] = LLVMBuildExtractValue(builder, value, 0, "");
            args[count++] = LLVMBuildExtractValue(builder, value, 1, "");
        } else if (ok && type == TYPE_BOOL) {
            // c has no i1, so a bool goes as a whole number
            args[count++] = LLVMBuildZExt(builder, value, i64, "");
        } else if (ok) {
            args[count++] = value;
        }
    }

    if (ok) {
        for (unsigned i = 0; i < count; i++)
            types[i] = LLVMTypeOf(args[i]);

        bool returns = !makes_string && instr->dst.type != TYPE_VOID;
        LLVMTypeRef func_type = LLVMFunctionType(returns ? i64 : LLVMVoidTypeInContext(gen->context), types, count, false);
        LLVMValueRef func = LLVMGetNamedFunction(gen->module, instr->runtime);
        if (!func)
            func = LLVMAddFunction(gen->module, instr->runtime, func_type);
        LLVMValueRef result = LLVMBuildCall2(builder, func_type, func, args, count, "");

        // numbers come back as an i64
        if (makes_string)
            result = LLVMBuildLoad2(builder, llvm_type(gen, dst), out, "");
        else if (dst == TYPE_BOOL)
            result = LLVMBuildICmp(builder, LLVMIntNE, result, LLVMConstInt(i64, 0, false), "");

        if (instr->dst.kind == IR_OPERAND_TEMP)
            gen->temps[instr->dst.as.index] = result;
    }

    free(args);
    free(types);
    return ok;
}

// at&t syntax like gcc, side effects so it is never dropped or moved. NULL when it failed
static LLVMValueRef build_asm(Codegen *gen, LLVMBuilderRef builder, const IrInstr *instr, LLVMValueRef *args) {
    char *code = NULL;
    char *constraints = NULL;
    size_t code_length = 0;
    size_t constraints_length = 0;
    LLVMTypeRef *params = calloc(instr->arg_count + 1, sizeof(LLVMTypeRef));
    LLVMValueRef call = NULL;
    if (!params)
        fail(gen, "out of memory");

    if (params && decode_string(gen, instr->a.as.str, &code, &code_length) &&
        decode_string(gen, instr->b.as.str, &constraints, &constraints_length)) {
        for (size_t i = 0; i < instr->arg_count; i++)
            params[i] = LLVMTypeOf(args[i]);
        bool has_result = instr->dst.kind == IR_OPERAND_TEMP;
        LLVMTypeRef result = has_result ? llvm_type(gen, instr->dst.type) : LLVMVoidTypeInContext(gen->context);
        LLVMTypeRef type = LLVMFunctionType(result, params, (unsigned)instr->arg_count, false);
        LLVMValueRef asm_value = LLVMGetInlineAsm(type, code, code_length, constraints, constraints_length, true, false,
                                                  LLVMInlineAsmDialectATT, false);
        call = LLVMBuildCall2(builder, type, asm_value, args, (unsigned)instr->arg_count, "");
    }

    free(code);
    free(constraints);
    free(params);
    return call;
}

static bool emit_asm(Codegen *gen, const IrInstr *instr) {
    LLVMValueRef *args = calloc(instr->arg_count + 1, sizeof(LLVMValueRef));
    bool ok = args != NULL;
    if (!ok)
        fail(gen, "out of memory");
    for (size_t i = 0; ok && i < instr->arg_count; i++)
        ok = operand(gen, instr->args[i], &args[i]);

    LLVMValueRef call = ok ? build_asm(gen, gen->builder, instr, args) : NULL;
    if (call && instr->dst.kind == IR_OPERAND_TEMP)
        gen->temps[instr->dst.as.index] = call;
    free(args);
    return call != NULL;
}

// llvm reports bad assembly here instead of failing the call that met it
static void on_diagnostic(LLVMDiagnosticInfoRef info, void *data) {
    Codegen *gen = data;
    if (LLVMGetDiagInfoSeverity(info) != LLVMDSError || gen->llvm_failed)
        return;
    gen->llvm_failed = true;
    char *text = LLVMGetDiagInfoDescription(info);
    // "<inline asm>:1:2: message" and then the line, only the message means anything to the user
    const char *message = text;
    for (int colons = 0; strncmp(text, "<inline asm>:", 13) == 0 && colons < 3 && *message; message++)
        colons += *message == ':';
    message += strspn(message, " ");
    fail(gen, "%.*s", (int)strcspn(message, "\n"), message);
    LLVMDisposeMessage(text);
}

// each asm is assembled alone first, so an error points at the asm that has it
static bool check_asm_alone(Codegen *gen, LLVMTargetMachineRef machine, const char *triple, const IrInstr *instr) {
    LLVMModuleRef module = LLVMModuleCreateWithNameInContext("asm", gen->context);
    LLVMBuilderRef builder = LLVMCreateBuilderInContext(gen->context);
    LLVMTypeRef *params = calloc(instr->arg_count + 1, sizeof(LLVMTypeRef));
    LLVMValueRef *args = calloc(instr->arg_count + 1, sizeof(LLVMValueRef));
    bool ok = params && args;
    if (!ok)
        fail(gen, "out of memory");

    if (ok) {
        LLVMSetTarget(module, triple);
        LLVMTargetDataRef layout = LLVMCreateTargetDataLayout(machine);
        LLVMSetModuleDataLayout(module, layout);
        LLVMDisposeTargetData(layout);
        for (size_t i = 0; i < instr->arg_count; i++)
            params[i] = llvm_type(gen, instr->args[i].type);
        LLVMTypeRef type = LLVMFunctionType(LLVMVoidTypeInContext(gen->context), params, (unsigned)instr->arg_count, false);
        LLVMValueRef func = LLVMAddFunction(module, "asm", type);
        LLVMPositionBuilderAtEnd(builder, LLVMAppendBasicBlockInContext(gen->context, func, ""));
        for (size_t i = 0; i < instr->arg_count; i++)
            args[i] = LLVMGetParam(func, (unsigned)i);
        ok = build_asm(gen, builder, instr, args) != NULL;
        LLVMBuildRetVoid(builder);
    }

    char *message = NULL;
    LLVMMemoryBufferRef object = NULL;
    if (ok && LLVMTargetMachineEmitToMemoryBuffer(machine, module, LLVMObjectFile, &message, &object) && !gen->llvm_failed)
        fail(gen, "%s", message);
    if (object)
        LLVMDisposeMemoryBuffer(object);
    LLVMDisposeMessage(message);
    if (ok && gen->llvm_failed) {
        place_error(gen, instr);
        ok = false;
    }

    free(params);
    free(args);
    LLVMDisposeBuilder(builder);
    LLVMDisposeModule(module);
    return ok;
}

static bool check_all_asm(Codegen *gen, LLVMTargetMachineRef machine, const char *triple) {
    for (size_t f = 0; f < gen->ir->func_count; f++) {
        const IrFunction *func = &gen->ir->funcs[f];
        for (size_t b = 0; b < func->block_count; b++) {
            for (size_t i = 0; i < func->blocks[b].count; i++) {
                const IrInstr *instr = &func->blocks[b].instrs[i];
                if (instr->op == IR_ASM && !check_asm_alone(gen, machine, triple, instr))
                    return false;
            }
        }
    }
    return true;
}

static bool emit_call(Codegen *gen, const IrInstr *instr) {
    if (instr->is_builtin && instr->builtin == IR_BUILTIN_PANIC) {
        LLVMValueRef message;
        if (!operand(gen, instr->args[0], &message))
            return false;

        emit_panic(gen, instr, LLVMBuildExtractValue(gen->builder, message, 0, ""),
                   LLVMBuildExtractValue(gen->builder, message, 1, ""));
        return true;
    }

    if (instr->is_builtin && instr->builtin == IR_BUILTIN_RUNTIME)
        return emit_runtime(gen, instr);

    if (instr->is_builtin)
        return emit_print(gen, instr);

    LLVMValueRef *args = NULL;
    if (instr->arg_count > 0) {
        args = calloc(instr->arg_count, sizeof(LLVMValueRef));
        if (!args)
            return fail(gen, "out of memory");
    }

    // c wants a nul at the end of a str, so it gets a copy that is freed once the call returns
    const IrFunction *callee = &gen->ir->funcs[instr->func];
    bool is_extern = callee->is_extern;
    LLVMTypeRef ptr = LLVMPointerTypeInContext(gen->context, 0);
    for (size_t i = 0; i < instr->arg_count; i++) {
        if (!operand(gen, instr->args[i], &args[i])) {
            free(args);
            return false;
        }
        // a String lent to a str passes its text, ptr and len come first in both
        if (instr->args[i].type == TYPE_STRING && callee->param_types[i] == TYPE_STR) {
            LLVMValueRef text = LLVMGetUndef(gen->str_type);
            for (unsigned part = 0; part < 2; part++)
                text = LLVMBuildInsertValue(gen->builder, text, LLVMBuildExtractValue(gen->builder, args[i], part, ""), part, "");
            args[i] = text;
        }
        if (is_extern && callee->param_types[i] == TYPE_STR) {
            LLVMValueRef parts[] = {gen->source_name, i32_const(gen, instr->line), i32_const(gen, instr->column),
                                    LLVMBuildExtractValue(gen->builder, args[i], 0, ""),
                                    LLVMBuildExtractValue(gen->builder, args[i], 1, "")};
            args[i] = call_runtime(gen, "nili_c_text", ptr, parts, 5);
        }
    }

    LLVMValueRef result = LLVMBuildCall2(
        gen->builder,
        gen->func_types[instr->func],
        gen->funcs[instr->func],
        args,
        (unsigned)instr->arg_count,
        ""
    );
    for (size_t i = 0; is_extern && i < instr->arg_count; i++) {
        if (callee->param_types[i] == TYPE_STR)
            LLVMBuildCall2(gen->builder, gen->free_type, gen->free_func, &args[i], 1, "");
    }
    free(args);

    if (instr->dst.kind == IR_OPERAND_TEMP)
        gen->temps[instr->dst.as.index] = result;
    return true;
}

// align(n) only ever raises a variable above what its type needs
static void raise_align(Codegen *gen, LLVMValueRef value, Type type, uint32_t align) {
    LLVMTargetDataRef layout = LLVMGetModuleDataLayout(gen->module);
    if (align > LLVMABIAlignmentOfType(layout, llvm_type(gen, type)))
        LLVMSetAlignment(value, align);
}

static bool is_unaligned(Codegen *gen, IrOperand op) {
    return op.kind == IR_OPERAND_TEMP && gen->unaligned[op.as.index];
}

static bool emit_instr(Codegen *gen, const IrFunction *func, const IrInstr *instr) {
    LLVMBuilderRef builder = gen->builder;
    LLVMValueRef a;
    LLVMValueRef b;
    LLVMValueRef result = NULL;

    if (!operand(gen, instr->a, &a) || !operand(gen, instr->b, &b))
        return false;

    switch (instr->op) {
        case IR_LOAD:
            result = LLVMBuildLoad2(builder, slot_type(gen, func, instr->slot), slot_ptr(gen, instr->slot), "");
            break;

        case IR_STORE:
            LLVMBuildStore(builder, a, slot_ptr(gen, instr->slot));
            break;

        case IR_NEG:
            if (type_is_float(instr->a.type))
                result = LLVMBuildFNeg(builder, a, "");
            else
                result = checked(gen, instr, "llvm.ssub.with.overflow", LLVMConstInt(LLVMTypeOf(a), 0, false), a);
            break;

        case IR_NOT:
            result = LLVMBuildNot(builder, a, "");
            break;

        case IR_CONVERT:
            result = convert(gen, instr, instr->a.type, instr->dst.type, a);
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
            result = arithmetic(gen, instr, instr->op, instr->a.type, a, b);
            break;

        case IR_EQ:
        case IR_NE:
        case IR_LT:
        case IR_LE:
        case IR_GT:
        case IR_GE:
            result = compare(gen, instr->op, instr->a.type, a, b);
            break;

        case IR_ADDR:
            result = slot_ptr(gen, instr->slot);
            break;

        case IR_INDEX:
            result = emit_index(gen, instr, a, b);
            gen->unaligned[instr->dst.as.index] = is_unaligned(gen, instr->a);
            break;

        case IR_READ:
            result = LLVMBuildLoad2(builder, llvm_type(gen, instr->dst.type), a, "");
            if (is_unaligned(gen, instr->a))
                LLVMSetAlignment(result, 1);
            break;

        // volatile so a device register is read and written each time the code says so
        case IR_PTR_READ:
            result = LLVMBuildLoad2(builder, llvm_type(gen, instr->dst.type), a, "");
            LLVMSetVolatile(result, true);
            break;

        case IR_PTR_WRITE:
            LLVMSetVolatile(LLVMBuildStore(builder, b, a), true);
            break;

        // no inbounds, a raw address may point anywhere
        case IR_PTR_OFFSET: {
            LLVMTypeRef elem = llvm_type(gen, type_info(instr->a.type)->elem);
            result = LLVMBuildGEP2(builder, elem, a, &b, 1, "");
            break;
        }

        case IR_SIZE_OF:
            result = LLVMSizeOf(llvm_type(gen, instr->a.type));
            break;

        case IR_ALIGN_OF:
            result = LLVMAlignOf(llvm_type(gen, instr->a.type));
            break;

        case IR_ASM:
            return emit_asm(gen, instr);

        case IR_FUNC_ADDR:
            result = LLVMBuildPtrToInt(builder, gen->funcs[instr->func], LLVMInt64TypeInContext(gen->context), "");
            break;

        case IR_WRITE: {
            LLVMValueRef store = LLVMBuildStore(builder, b, a);
            if (is_unaligned(gen, instr->a))
                LLVMSetAlignment(store, 1);
            break;
        }

        case IR_FIELD:
            result = LLVMBuildStructGEP2(builder, llvm_type(gen, type_info(instr->a.type)->elem), a,
                                         (unsigned)instr->b.as.int_value, "");
            gen->unaligned[instr->dst.as.index] = is_unaligned(gen, instr->a) || type_info(type_info(instr->a.type)->elem)->is_packed;
            break;

        case IR_ARRAY:
        case IR_STRUCT:
            if (!emit_aggregate(gen, instr, &result))
                return false;
            break;

        case IR_FILL:
            result = emit_fill(gen, instr, a);
            break;

        case IR_SLICE: {
            LLVMValueRef c;
            if (!operand(gen, instr->c, &c))
                return false;
            result = emit_slice(gen, instr, a, b, c);
            break;
        }

        case IR_LEN:
            result = LLVMBuildExtractValue(builder, a, 1, "");
            break;

        case IR_BOX:
            result = emit_box(gen, instr, a);
            break;

        case IR_DROP:
            call_drop(gen, type_info(instr->a.type)->elem, a);
            break;

        case IR_VEC_PUSH:
        case IR_VEC_POP:
        case IR_VEC_INSERT:
        case IR_VEC_REMOVE:
        case IR_VEC_CLEAR:
        case IR_VEC_CONTAINS:
        case IR_VEC_FROM:
        case IR_VEC_CLONE:
            if (!emit_vec(gen, instr, a, b, &result))
                return false;
            break;

        // a Vec, a String and a str all start with their pointer
        case IR_VEC_PTR: {
            LLVMValueRef length;
            vec_parts(gen, a, &result, &length);
            break;
        }

        case IR_MAP_INSERT:
        case IR_MAP_GET:
        case IR_MAP_CONTAINS:
        case IR_MAP_REMOVE:
        case IR_MAP_KEYS:
        case IR_MAP_CLEAR:
        case IR_MAP_AT:
            if (!emit_map(gen, instr, a, b, &result))
                return false;
            break;

        case IR_CALL:
            return emit_call(gen, instr);

        case IR_RET:
            if (a)
                LLVMBuildRet(builder, a);
            else
                LLVMBuildRetVoid(builder);
            break;

        case IR_JMP:
            LLVMBuildBr(builder, gen->blocks[instr->then_block]);
            break;

        case IR_BR:
            LLVMBuildCondBr(builder, a, gen->blocks[instr->then_block], gen->blocks[instr->else_block]);
            break;

        case IR_UNREACHABLE:
            LLVMBuildUnreachable(builder);
            break;
    }

    if (instr->dst.kind == IR_OPERAND_TEMP)
        gen->temps[instr->dst.as.index] = result;
    return true;
}

static bool emit_func(Codegen *gen, size_t index) {
    const IrFunction *func = &gen->ir->funcs[index];
    gen->func = gen->funcs[index];

    gen->slots = calloc(func->slot_count + 1, sizeof(LLVMValueRef));
    gen->temps = calloc(func->temp_count + 1, sizeof(LLVMValueRef));
    gen->unaligned = calloc(func->temp_count + 1, sizeof(bool));
    gen->blocks = calloc(func->block_count + 1, sizeof(LLVMBasicBlockRef));
    bool ok = gen->slots && gen->temps && gen->unaligned && gen->blocks;
    if (!ok)
        fail(gen, "out of memory");

    for (size_t b = 0; ok && b < func->block_count; b++)
        gen->blocks[b] = LLVMAppendBasicBlockInContext(gen->context, gen->func, "");

    // every slot is an alloca in the entry block so mem2reg can turn them into registers
    if (ok) {
        LLVMPositionBuilderAtEnd(gen->builder, gen->blocks[0]);
        for (size_t s = 0; s < func->slot_count; s++) {
            gen->slots[s] = LLVMBuildAlloca(gen->builder, llvm_type(gen, func->slots[s].type), "");
            raise_align(gen, gen->slots[s], func->slots[s].type, func->slots[s].align);
        }
    }

    for (size_t b = 0; ok && b < func->block_count; b++) {
        LLVMPositionBuilderAtEnd(gen->builder, gen->blocks[b]);
        for (size_t i = 0; ok && i < func->blocks[b].count; i++)
            ok = emit_instr(gen, func, &func->blocks[b].instrs[i]);
    }

    free(gen->slots);
    free(gen->temps);
    free(gen->unaligned);
    free(gen->blocks);
    return ok;
}

// c callers widen small numbers and bools, and callees may count on it
static void c_extensions(Codegen *gen, LLVMValueRef func, const IrFunction *ir) {
    unsigned sign = LLVMGetEnumAttributeKindForName("signext", 7);
    unsigned zero = LLVMGetEnumAttributeKindForName("zeroext", 7);
    for (size_t p = 0; p <= ir->param_count; p++) {
        // index 0 is the return value, params start at 1
        Type type = p == 0 ? ir->return_type : ir->param_types[p - 1];
        bool small = type == TYPE_BOOL || (type_is_integer(type) && type_bits(type) < 32);
        if (small) {
            unsigned kind = type_is_signed(type) ? sign : zero;
            LLVMAddAttributeAtIndex(func, (LLVMAttributeIndex)p, LLVMCreateEnumAttribute(gen->context, kind, 0));
        }
    }
}

static bool declare_funcs(Codegen *gen) {
    const IrModule *ir = gen->ir;

    for (size_t i = 0; i < ir->func_count; i++) {
        const IrFunction *func = &ir->funcs[i];
        LLVMTypeRef *params = calloc(func->param_count + 1, sizeof(LLVMTypeRef));
        char *name = symbol_name(func->name);
        if (!params || !name) {
            free(params);
            free(name);
            return fail(gen, "out of memory");
        }

        for (size_t p = 0; p < func->param_count; p++) {
            bool c_text = func->is_extern && func->param_types[p] == TYPE_STR;
            params[p] = c_text ? LLVMPointerTypeInContext(gen->context, 0) : llvm_type(gen, func->param_types[p]);
        }

        gen->func_types[i] = LLVMFunctionType(
            llvm_type(gen, func->return_type), params, (unsigned)func->param_count, false
        );
        if (func->is_extern || func->is_export) {
            // two externs of the same c function share one declaration
            char *c_name = malloc(func->name.length + 1);
            if (c_name) {
                memcpy(c_name, func->name.start, func->name.length);
                c_name[func->name.length] = '\0';
            }
            LLVMValueRef found = c_name ? LLVMGetNamedFunction(gen->module, c_name) : NULL;
            gen->funcs[i] = found ? found : c_name ? LLVMAddFunction(gen->module, c_name, gen->func_types[i]) : NULL;
            free(c_name);
            if (!gen->funcs[i]) {
                free(params);
                free(name);
                return fail(gen, "out of memory");
            }
            c_extensions(gen, gen->funcs[i], func);
        } else {
            gen->funcs[i] = LLVMAddFunction(gen->module, name, gen->func_types[i]);
            LLVMSetLinkage(gen->funcs[i], LLVMInternalLinkage);
        }
        free(params);
        free(name);
    }

    for (size_t i = 0; i < ir->global_count; i++) {
        LLVMTypeRef type = llvm_type(gen, ir->globals[i].type);
        char *name = symbol_name(ir->globals[i].name);
        if (!name)
            return fail(gen, "out of memory");

        gen->globals[i] = LLVMAddGlobal(gen->module, type, name);
        LLVMSetInitializer(gen->globals[i], LLVMConstNull(type));
        LLVMSetLinkage(gen->globals[i], LLVMInternalLinkage);
        raise_align(gen, gen->globals[i], ir->globals[i].type, ir->globals[i].align);
        free(name);
    }

    return true;
}

// the c main runs .init first, then the nili main, and turns its result into the exit code
static bool emit_entry(Codegen *gen) {
    const IrModule *ir = gen->ir;
    size_t main_index = ir->func_count;
    size_t init_index = ir->func_count;

    for (size_t i = 0; i < ir->func_count; i++) {
        Token name = ir->funcs[i].name;
        if (ir->funcs[i].is_init)
            init_index = i;
        else if (name.length == 4 && memcmp(name.start, "main", 4) == 0)
            main_index = i;
    }

    if (main_index == ir->func_count)
        return fail(gen, "missing func main");

    const IrFunction *nili_main = &ir->funcs[main_index];
    if (nili_main->param_count != 0 ||
        (nili_main->return_type != TYPE_VOID && nili_main->return_type != TYPE_INT))
        return fail(gen, "main must take no parameters and return int or nothing");

    LLVMTypeRef i32 = LLVMInt32TypeInContext(gen->context);
    LLVMTypeRef ptr = LLVMPointerTypeInContext(gen->context, 0);
    LLVMTypeRef params[] = {i32, ptr};
    LLVMValueRef entry = LLVMAddFunction(gen->module, "main", LLVMFunctionType(i32, params, 2, false));
    LLVMPositionBuilderAtEnd(gen->builder, LLVMAppendBasicBlockInContext(gen->context, entry, ""));

    // arg() reads them later
    LLVMTypeRef set_args_type = LLVMFunctionType(LLVMVoidTypeInContext(gen->context), params, 2, false);
    LLVMValueRef set_args = LLVMAddFunction(gen->module, "nili_set_args", set_args_type);
    LLVMValueRef args[] = {LLVMGetParam(entry, 0), LLVMGetParam(entry, 1)};
    LLVMBuildCall2(gen->builder, set_args_type, set_args, args, 2, "");

    if (init_index != ir->func_count)
        LLVMBuildCall2(gen->builder, gen->func_types[init_index], gen->funcs[init_index], NULL, 0, "");

    LLVMValueRef result = LLVMBuildCall2(
        gen->builder, gen->func_types[main_index], gen->funcs[main_index], NULL, 0, ""
    );

    // exit codes are one byte, so 256 would silently become 0
    if (nili_main->return_type == TYPE_INT) {
        IrInstr where = {.line = nili_main->line, .column = nili_main->column};
        gen->func = entry;
        LLVMValueRef too_big = LLVMBuildICmp(gen->builder, LLVMIntUGT, result,
                                             LLVMConstInt(LLVMInt64TypeInContext(gen->context), 255, false), "");
        emit_check(gen, &where, too_big, "main returned an exit code outside 0..255");
        LLVMBuildRet(gen->builder, LLVMBuildTrunc(gen->builder, result, i32, ""));
    } else {
        LLVMBuildRet(gen->builder, LLVMConstInt(i32, 0, false));
    }

    return true;
}

// with no runtime, every panic goes to the program's own ikwid func panic(message: str), and stays there
// if it ever returns
static bool emit_panics(Codegen *gen) {
    const IrModule *ir = gen->ir;
    size_t user = ir->func_count;
    for (size_t i = 0; i < ir->func_count; i++) {
        const IrFunction *func = &ir->funcs[i];
        Token name = func->name;
        if (!func->owned_name && !func->is_extern && name.length == 5 && memcmp(name.start, "panic", 5) == 0 &&
            func->param_count == 1 && func->param_types[0] == TYPE_STR)
            user = i;
    }
    if (user == ir->func_count)
        return fail(gen, "a freestanding build needs an ikwid func panic(message: str) for things that go wrong");

    LLVMValueRef panics[] = {gen->panic_func, gen->panic_index_func, gen->panic_slice_func};
    const char *messages[] = {NULL, "index out of bounds", "slice out of bounds"};
    for (size_t p = 0; p < 3; p++) {
        LLVMSetLinkage(panics[p], LLVMInternalLinkage);
        LLVMPositionBuilderAtEnd(gen->builder, LLVMAppendBasicBlockInContext(gen->context, panics[p], ""));
        LLVMValueRef message = messages[p] ? const_str(gen, messages[p], strlen(messages[p])) : LLVMGetUndef(gen->str_type);
        if (!messages[p]) {
            message = LLVMBuildInsertValue(gen->builder, message, LLVMGetParam(panics[p], 3), 0, "");
            message = LLVMBuildInsertValue(gen->builder, message, LLVMGetParam(panics[p], 4), 1, "");
        }
        LLVMBuildCall2(gen->builder, gen->func_types[user], gen->funcs[user], &message, 1, "");
        LLVMBasicBlockRef stay = LLVMAppendBasicBlockInContext(gen->context, panics[p], "");
        LLVMBuildBr(gen->builder, stay);
        LLVMPositionBuilderAtEnd(gen->builder, stay);
        LLVMBuildBr(gen->builder, stay);
    }
    return true;
}

// .init goes where the linker collects constructors, the optimizer then folds the values it can work out
// into the globals themselves
static void add_init(Codegen *gen) {
    const IrModule *ir = gen->ir;
    for (size_t i = 0; i < ir->func_count; i++) {
        if (!ir->funcs[i].is_init)
            continue;
        LLVMTypeRef ptr = LLVMPointerTypeInContext(gen->context, 0);
        LLVMTypeRef i32 = LLVMInt32TypeInContext(gen->context);
        LLVMTypeRef fields[] = {i32, ptr, ptr};
        LLVMTypeRef entry = LLVMStructTypeInContext(gen->context, fields, 3, false);
        LLVMValueRef values[] = {LLVMConstInt(i32, 65535, false), gen->funcs[i], LLVMConstNull(ptr)};
        LLVMValueRef first = LLVMConstNamedStruct(entry, values, 3);
        LLVMValueRef ctors = LLVMAddGlobal(gen->module, LLVMArrayType2(entry, 1), "llvm.global_ctors");
        LLVMSetInitializer(ctors, LLVMConstArray2(entry, &first, 1));
        LLVMSetLinkage(ctors, LLVMAppendingLinkage);
    }
}

// whatever is still only declared and named like the runtime has nothing to link against
static bool no_runtime_left(Codegen *gen) {
    for (LLVMValueRef f = LLVMGetFirstFunction(gen->module); f; f = LLVMGetNextFunction(f)) {
        size_t length;
        const char *name = LLVMGetValueName2(f, &length);
        bool runtime = (length > 5 && memcmp(name, "nili_", 5) == 0) || strcmp(name, "printf") == 0;
        // only a guard, the calls that need an os were already reported where they are
        if (runtime && LLVMIsDeclaration(f) && LLVMGetFirstUse(f))
            return fail(gen, "this program needs %s from the runtime, which a freestanding build does not have; "
                             "String, Vec, Map, print and the io builtins need it", name);
    }
    return true;
}

static bool build(Codegen *gen) {
    const IrModule *ir = gen->ir;
    LLVMContextRef context = gen->context;
    LLVMTypeRef ptr = LLVMPointerTypeInContext(context, 0);
    LLVMTypeRef i32 = LLVMInt32TypeInContext(context);
    LLVMTypeRef i64 = LLVMInt64TypeInContext(context);

    gen->str_type = LLVMStructCreateNamed(context, "str");
    LLVMTypeRef str_fields[] = {ptr, i64};
    LLVMStructSetBody(gen->str_type, str_fields, 2, false);
    gen->slice_type = LLVMStructCreateNamed(context, "slice");
    LLVMStructSetBody(gen->slice_type, str_fields, 2, false);
    // ptr and len come first like in str, so code that reads text takes either
    gen->string_type = LLVMStructCreateNamed(context, "String");
    LLVMTypeRef string_fields[] = {ptr, i64, i64};
    LLVMStructSetBody(gen->string_type, string_fields, 3, false);
    gen->vec_type = LLVMStructCreateNamed(context, "Vec");
    LLVMStructSetBody(gen->vec_type, string_fields, 3, false);

    LLVMTypeRef printf_params[] = {ptr};
    gen->printf_type = LLVMFunctionType(i32, printf_params, 1, true);
    gen->printf_func = LLVMAddFunction(gen->module, "printf", gen->printf_type);

    LLVMTypeRef memcmp_params[] = {ptr, ptr, i64};
    gen->memcmp_type = LLVMFunctionType(i32, memcmp_params, 3, false);
    gen->memcmp_func = LLVMAddFunction(gen->module, "memcmp", gen->memcmp_type);

    LLVMTypeRef format_params[] = {ptr, LLVMDoubleTypeInContext(context)};
    gen->format_float_type = LLVMFunctionType(i64, format_params, 2, false);
    gen->format_float_func = LLVMAddFunction(gen->module, "nili_format_float", gen->format_float_type);

    gen->malloc_type = LLVMFunctionType(ptr, &i64, 1, false);
    gen->malloc_func = LLVMAddFunction(gen->module, "malloc", gen->malloc_type);
    gen->free_type = LLVMFunctionType(LLVMVoidTypeInContext(context), &ptr, 1, false);
    gen->free_func = LLVMAddFunction(gen->module, "free", gen->free_type);

    LLVMTypeRef panic_params[] = {ptr, i32, i32, ptr, i64};
    gen->panic_type = LLVMFunctionType(LLVMVoidTypeInContext(context), panic_params, 5, false);
    gen->panic_func = LLVMAddFunction(gen->module, "nili_panic", gen->panic_type);
    unsigned noreturn = LLVMGetEnumAttributeKindForName("noreturn", 8);
    LLVMAddAttributeAtIndex(gen->panic_func, LLVMAttributeFunctionIndex, LLVMCreateEnumAttribute(context, noreturn, 0));
    gen->source_name = const_cstr(gen, ir->source_name ? ir->source_name : "<unknown>");

    LLVMTypeRef panic_index_params[] = {ptr, i32, i32, i64, i32, i64};
    gen->panic_index_type = LLVMFunctionType(LLVMVoidTypeInContext(context), panic_index_params, 6, false);
    gen->panic_index_func = LLVMAddFunction(gen->module, "nili_panic_index", gen->panic_index_type);
    LLVMAddAttributeAtIndex(gen->panic_index_func, LLVMAttributeFunctionIndex, LLVMCreateEnumAttribute(context, noreturn, 0));

    LLVMTypeRef panic_slice_params[] = {ptr, i32, i32, i64, i32, i64, i32, i64};
    gen->panic_slice_type = LLVMFunctionType(LLVMVoidTypeInContext(context), panic_slice_params, 8, false);
    gen->panic_slice_func = LLVMAddFunction(gen->module, "nili_panic_slice", gen->panic_slice_type);
    LLVMAddAttributeAtIndex(gen->panic_slice_func, LLVMAttributeFunctionIndex, LLVMCreateEnumAttribute(context, noreturn, 0));

    gen->funcs = calloc(ir->func_count + 1, sizeof(LLVMValueRef));
    gen->func_types = calloc(ir->func_count + 1, sizeof(LLVMTypeRef));
    gen->globals = calloc(ir->global_count + 1, sizeof(LLVMValueRef));
    if (!gen->funcs || !gen->func_types || !gen->globals)
        return fail(gen, "out of memory");

    if (!declare_funcs(gen))
        return false;

    for (size_t i = 0; i < ir->func_count; i++) {
        if (!ir->funcs[i].is_extern && !emit_func(gen, i))
            return false;
    }

    if (gen->freestanding) {
        if (!emit_panics(gen) || !no_runtime_left(gen))
            return false;
        add_init(gen);
    } else if (!emit_entry(gen)) {
        return false;
    }

    char *message = NULL;
    if (LLVMVerifyModule(gen->module, LLVMReturnStatusAction, &message)) {
        fail(gen, "llvm verify failed: %s", message);
        LLVMDisposeMessage(message);
        return false;
    }
    LLVMDisposeMessage(message);

    return true;
}

static bool codegen_init(Codegen *gen, const IrModule *ir, bool freestanding, CodegenError *error) {
    *error = (CodegenError){0};
    *gen = (Codegen){.ir = ir, .error = error, .freestanding = freestanding};
    gen->context = LLVMContextCreate();
    gen->module = LLVMModuleCreateWithNameInContext("nili", gen->context);
    gen->builder = LLVMCreateBuilderInContext(gen->context);
    return build(gen);
}

static void codegen_dispose(Codegen *gen) {
    free(gen->drop_types);
    free(gen->drop_funcs);
    free(gen->funcs);
    free(gen->func_types);
    free(gen->globals);
    LLVMDisposeBuilder(gen->builder);
    LLVMDisposeModule(gen->module);
    LLVMContextDispose(gen->context);
}

bool codegen_print(FILE *out, const IrModule *module, CodegenError *error) {
    Codegen gen;
    bool ok = codegen_init(&gen, module, false, error);

    if (ok) {
        char *text = LLVMPrintModuleToString(gen.module);
        fputs(text, out);
        LLVMDisposeMessage(text);
    }

    codegen_dispose(&gen);
    return ok;
}

// what a kernel's code may use on each cpu. the float and vector registers are not saved on interrupts,
// so floats are done in software. aarch64 also gets no unaligned access, which faults before the mmu is on
static const char *kernel_features(const char *arch) {
    if (strcmp(arch, "x86_64") == 0)
        return "-mmx,-sse,-sse2,-sse3,-ssse3,-sse4.1,-sse4.2,-avx,-avx2,+soft-float";
    if (strcmp(arch, "aarch64") == 0)
        return "+strict-align,-neon,-fp-armv8";
    if (strcmp(arch, "riscv64") == 0)
        return "+m,+a,+c";
    return NULL;
}

bool codegen_object(const IrModule *module, const char *path, bool freestanding, const char *arch,
                    CodegenError *error) {
    Codegen gen;
    bool ok = codegen_init(&gen, module, freestanding, error);
    if (!ok) {
        codegen_dispose(&gen);
        return false;
    }

    LLVMInitializeNativeTarget();
    LLVMInitializeNativeAsmPrinter();
    // asm("...") is assembled by the target's parser
    LLVMInitializeNativeAsmParser();
    // the cpus a kernel can be built for from any machine
    LLVMInitializeX86TargetInfo();
    LLVMInitializeX86Target();
    LLVMInitializeX86TargetMC();
    LLVMInitializeX86AsmPrinter();
    LLVMInitializeX86AsmParser();
    LLVMInitializeAArch64TargetInfo();
    LLVMInitializeAArch64Target();
    LLVMInitializeAArch64TargetMC();
    LLVMInitializeAArch64AsmPrinter();
    LLVMInitializeAArch64AsmParser();
    LLVMInitializeRISCVTargetInfo();
    LLVMInitializeRISCVTarget();
    LLVMInitializeRISCVTargetMC();
    LLVMInitializeRISCVAsmPrinter();
    LLVMInitializeRISCVAsmParser();

    char *triple = LLVMGetDefaultTargetTriple();
    char *message = NULL;
    LLVMTargetRef target;
    LLVMTargetMachineRef machine = NULL;

    // a kernel runs with no os under it. interrupts may land on the stack below the stack pointer,
    // so there is no red zone
    char bare[64];
    const char *features = "";
    if (freestanding) {
        snprintf(bare, sizeof(bare), "%.*s", (int)strcspn(triple, "-"), triple);
        // macos calls it arm64
        if (strcmp(bare, "arm64") == 0)
            snprintf(bare, sizeof(bare), "aarch64");
        if (arch)
            snprintf(bare, sizeof(bare), "%s", arch);
        features = kernel_features(bare);
        if (!features) {
            ok = fail(&gen, "cannot build a kernel for %s, the targets are x86_64, aarch64 and riscv64", bare);
            LLVMDisposeMessage(triple);
            codegen_dispose(&gen);
            return false;
        }
        snprintf(bare + strlen(bare), sizeof(bare) - strlen(bare), "-unknown-none-elf");
        LLVMDisposeMessage(triple);
        triple = LLVMCreateMessage(bare);
        unsigned noredzone = LLVMGetEnumAttributeKindForName("noredzone", 9);
        for (LLVMValueRef f = LLVMGetFirstFunction(gen.module); f; f = LLVMGetNextFunction(f)) {
            if (LLVMIsDeclaration(f))
                continue;
            LLVMAddAttributeAtIndex(f, LLVMAttributeFunctionIndex, LLVMCreateEnumAttribute(gen.context, noredzone, 0));
            // like -ffreestanding, malloc and memset are the kernel's own and are not turned into calloc
            LLVMAddAttributeAtIndex(f, LLVMAttributeFunctionIndex,
                                    LLVMCreateStringAttribute(gen.context, "no-builtins", 11, "", 0));
            // the runtime core is only there for this program, what it does not call is dropped
            size_t length;
            if (strncmp(LLVMGetValueName2(f, &length), "nili_", 5) == 0)
                LLVMSetLinkage(f, LLVMInternalLinkage);
        }
    }

    if (LLVMGetTargetFromTriple(triple, &target, &message)) {
        ok = fail(&gen, "no target for %s: %s", triple, message);
    } else {
        machine = LLVMCreateTargetMachine(
            target, triple, "generic", features, LLVMCodeGenLevelDefault, LLVMRelocPIC, LLVMCodeModelDefault
        );

        LLVMSetTarget(gen.module, triple);
        LLVMTargetDataRef layout = LLVMCreateTargetDataLayout(machine);
        LLVMSetModuleDataLayout(gen.module, layout);
        LLVMDisposeTargetData(layout);
        LLVMContextSetDiagnosticHandler(gen.context, on_diagnostic, &gen);
        ok = check_all_asm(&gen, machine, triple);

        LLVMPassBuilderOptionsRef options = LLVMCreatePassBuilderOptions();
        LLVMErrorRef pass_error = !ok ? NULL : LLVMRunPasses(gen.module, "default<O2>", machine, options);
        LLVMDisposePassBuilderOptions(options);
        if (pass_error) {
            char *pass_message = LLVMGetErrorMessage(pass_error);
            ok = fail(&gen, "llvm passes failed: %s", pass_message);
            LLVMDisposeErrorMessage(pass_message);
        }

        // nothing runs constructors before a kernel, so what the optimizer could not fold stays unset.
        // what it did fold leaves an empty list behind
        LLVMValueRef ctors = LLVMGetNamedGlobal(gen.module, "llvm.global_ctors");
        if (ok && freestanding && ctors && LLVMGetArrayLength2(LLVMGlobalGetValueType(ctors)) > 0)
            ok = fail(&gen, "a freestanding build has nothing that runs code before it starts, "
                            "so globals need values like numbers and arrays of them, and no other top level code");

        // llvm wants a mutable path here
        if (ok && LLVMTargetMachineEmitToFile(machine, gen.module, (char *)path, LLVMObjectFile, &message) &&
            !gen.llvm_failed)
            ok = fail(&gen, "cannot write %s: %s", path, message);
        ok = ok && !gen.llvm_failed;
    }

    LLVMDisposeMessage(message);
    LLVMDisposeMessage(triple);
    if (machine)
        LLVMDisposeTargetMachine(machine);
    codegen_dispose(&gen);
    return ok;
}
