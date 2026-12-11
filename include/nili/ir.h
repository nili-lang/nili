#ifndef NILI_IR_H
#define NILI_IR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <nili/ast.h>
#include <nili/type.h>

typedef enum {
    IR_OPERAND_NONE,
    IR_OPERAND_TEMP,
    IR_OPERAND_PARAM,
    IR_OPERAND_INT,
    IR_OPERAND_FLOAT,
    IR_OPERAND_BOOL,
    IR_OPERAND_STR,
    // all zero bits of any type, fills the values of the other variants in an enum
    IR_OPERAND_ZERO
} IrOperandKind;

typedef struct {
    IrOperandKind kind;
    Type type;

    union {
        uint32_t index;
        uint64_t int_value;
        double float_value;
        bool bool_value;
        // raw bytes between the quotes, escapes are still in there
        Token str;
    } as;
} IrOperand;

typedef enum {
    IR_LOAD,
    IR_STORE,
    IR_NEG,
    IR_NOT,
    IR_CONVERT,
    IR_ADD,
    IR_SUB,
    IR_MUL,
    IR_DIV,
    IR_REM,
    // bit operators on integers, shr is arithmetic for signed types
    IR_AND,
    IR_OR,
    IR_XOR,
    IR_SHL,
    IR_SHR,
    // integer arithmetic that goes around instead of panicking
    IR_WRAP_ADD,
    IR_WRAP_SUB,
    IR_WRAP_MUL,
    IR_EQ,
    IR_NE,
    IR_LT,
    IR_LE,
    IR_GT,
    IR_GE,
    // addresses: addr takes a slot's address, index steps into an array and checks the bounds,
    // read and write go through an address
    IR_ADDR,
    IR_INDEX,
    IR_READ,
    IR_WRITE,
    // field steps from a struct address to field number b
    IR_FIELD,
    // array and struct build a value from args, fill repeats a into every element
    IR_ARRAY,
    IR_STRUCT,
    IR_FILL,
    // slice views a (an array address or a slice) from b to c, len reads a slice's length
    IR_SLICE,
    IR_LEN,
    // box puts a on the heap, drop frees everything the value at address a owns
    IR_BOX,
    IR_DROP,
    // Vec: a is the vec's address. push and insert put in their last operand, pop and remove take out,
    // from copies the array a onto the heap and clone copies the vec a
    IR_VEC_PUSH,
    IR_VEC_POP,
    IR_VEC_INSERT,
    IR_VEC_REMOVE,
    IR_VEC_CLEAR,
    IR_VEC_CONTAINS,
    IR_VEC_FROM,
    IR_VEC_CLONE,
    IR_VEC_PTR,
    // raw pointers: volatile read and write at address a, offset moves a by b items,
    // func_addr is where function func starts
    IR_PTR_READ,
    IR_PTR_WRITE,
    IR_PTR_OFFSET,
    IR_FUNC_ADDR,
    // the size or alignment of a's type in bytes, a is only there for its type
    IR_SIZE_OF,
    IR_ALIGN_OF,
    // inline assembly, a is the template and b the constraints, the values go in args
    IR_ASM,
    // Map: a is the map's address and b a key. at is the address of the key's value and panics without one
    IR_MAP_INSERT,
    IR_MAP_GET,
    IR_MAP_CONTAINS,
    IR_MAP_REMOVE,
    IR_MAP_KEYS,
    IR_MAP_CLEAR,
    IR_MAP_AT,
    IR_CALL,
    IR_RET,
    IR_JMP,
    IR_BR,
    IR_UNREACHABLE
} IrOp;

typedef struct {
    bool is_global;
    uint32_t index;
} IrSlotRef;

typedef enum {
    IR_BUILTIN_PRINT,
    IR_BUILTIN_PANIC,
    // a function from the c runtime, named by runtime
    IR_BUILTIN_RUNTIME
} IrBuiltin;

const char *ir_builtin_name(IrBuiltin builtin);

typedef struct {
    IrOp op;
    IrOperand dst;
    IrOperand a;
    IrOperand b;
    IrOperand c;
    IrSlotRef slot;

    // jmp and br targets
    uint32_t then_block;
    uint32_t else_block;

    // call target, builtins live outside the module
    bool is_builtin;
    IrBuiltin builtin;
    const char *runtime;
    uint32_t func;
    IrOperand *args;
    size_t arg_count;

    // source position for instructions that can panic, file is the module it came from
    uint32_t line;
    uint32_t column;
    uint32_t file;
} IrInstr;

typedef struct {
    IrInstr *instrs;
    size_t count;
    size_t capacity;
} IrBlock;

typedef struct {
    Token name;
    // counts earlier slots with the same name so shadowed ones print apart
    uint32_t version;
    Type type;
    // align(n) from the declaration, 0 for the type's own
    uint32_t align;
} IrSlot;

typedef struct {
    Token name;
    // methods get a made up name like Point.len, owned here
    char *owned_name;
    bool is_init;
    // a c function, only declared, called by its own name
    bool is_extern;
    // nili code that c calls by its own name, an extern func with a body
    bool is_export;
    Type return_type;
    // where the function is declared, for panics that belong to the whole function
    uint32_t line;
    uint32_t column;

    Type *param_types;
    size_t param_count;

    IrSlot *slots;
    size_t slot_count;
    size_t slot_capacity;

    IrBlock *blocks;
    size_t block_count;
    size_t block_capacity;

    uint32_t temp_count;
} IrFunction;

typedef struct {
    IrFunction *funcs;
    size_t func_count;
    size_t func_capacity;

    IrSlot *globals;
    size_t global_count;
    size_t global_capacity;

    // file name shown in panic messages, set by the driver
    const char *source_name;
} IrModule;

// expects a program that passed sema, returns null when out of memory
IrModule *ir_lower(const AstProgram *program);
void ir_module_free(IrModule *module);
void ir_module_print(FILE *out, const IrModule *module);

#endif
