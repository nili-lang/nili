#include <nili/ir.h>
#include <nili/lexer.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Token name;
    IrSlotRef ref;
    // the slot holds the address of the value, like `mut self`
    bool is_ref;
    // an owned local has a flag slot that says whether it still has to be dropped
    bool owned;
    IrSlotRef flag;
    // not a variable but a defer, run where the drops run
    const AstStmt *defer;
    // the file a global is in, the same name may be a global in another file too
    uint32_t module;
} Binding;

typedef struct {
    uint32_t continue_block;
    uint32_t break_block;
    // bindings from here on live inside the loop and are dropped by break and continue
    size_t binding_mark;
} Loop;

typedef struct {
    IrModule *module;
    size_t func;
    // the file of the code being lowered, its globals are the ones its plain names mean
    uint32_t file;
    uint32_t block;
    size_t scope_depth;
    // bindings from here on belong to the current function and are dropped by return
    size_t func_mark;
    bool has_init;
    size_t init_func;
    uint32_t init_block;

    Binding *bindings;
    size_t binding_count;
    size_t binding_capacity;

    Loop *loops;
    size_t loop_count;
    size_t loop_capacity;
} Lowerer;

static bool grow(void **items, size_t *capacity, size_t count, size_t item_size) {
    if (count < *capacity)
        return true;

    size_t new_cap = *capacity == 0 ? 8 : *capacity * 2;
    void *grown = realloc(*items, new_cap * item_size);
    if (!grown)
        return false;

    *items = grown;
    *capacity = new_cap;
    return true;
}

static bool same_name(Token a, Token b) {
    return a.length == b.length && memcmp(a.start, b.start, a.length) == 0;
}

static IrFunction *current_func(Lowerer *lowerer) {
    return &lowerer->module->funcs[lowerer->func];
}

static bool new_block(Lowerer *lowerer, uint32_t *out) {
    IrFunction *func = current_func(lowerer);
    if (!grow((void **)&func->blocks, &func->block_capacity, func->block_count, sizeof(IrBlock)))
        return false;

    func->blocks[func->block_count] = (IrBlock){0};
    *out = (uint32_t)func->block_count++;
    return true;
}

static bool is_terminator(IrOp op) {
    return op == IR_RET || op == IR_JMP || op == IR_BR || op == IR_UNREACHABLE;
}

static bool block_terminated(Lowerer *lowerer) {
    IrBlock *block = &current_func(lowerer)->blocks[lowerer->block];
    return block->count > 0 && is_terminator(block->instrs[block->count - 1].op);
}

static bool emit(Lowerer *lowerer, IrInstr instr) {
    // code after a return still needs a block, it just never runs
    if (block_terminated(lowerer) && !new_block(lowerer, &lowerer->block))
        return false;

    IrBlock *block = &current_func(lowerer)->blocks[lowerer->block];
    if (!grow((void **)&block->instrs, &block->capacity, block->count, sizeof(IrInstr)))
        return false;

    instr.file = lowerer->file;
    block->instrs[block->count++] = instr;
    return true;
}

static IrOperand new_temp(Lowerer *lowerer, Type type) {
    IrOperand temp = {.kind = IR_OPERAND_TEMP, .type = type};
    temp.as.index = current_func(lowerer)->temp_count++;
    return temp;
}

static uint32_t slot_version(const IrSlot *slots, size_t count, Token name) {
    uint32_t version = 0;
    for (size_t i = 0; i < count; i++) {
        if (same_name(slots[i].name, name))
            version++;
    }
    return version;
}

static bool bind(Lowerer *lowerer, Token name, IrSlotRef ref) {
    if (!grow((void **)&lowerer->bindings, &lowerer->binding_capacity, lowerer->binding_count, sizeof(Binding)))
        return false;

    lowerer->bindings[lowerer->binding_count++] = (Binding){.name = name, .ref = ref, .module = lowerer->file};
    return true;
}

static bool declare_slot(Lowerer *lowerer, Token name, Type type, IrSlotRef *out) {
    IrModule *module = lowerer->module;
    IrSlot **slots;
    size_t *count;
    size_t *capacity;

    if (lowerer->scope_depth == 0) {
        slots = &module->globals;
        count = &module->global_count;
        capacity = &module->global_capacity;
    } else {
        IrFunction *func = current_func(lowerer);
        slots = &func->slots;
        count = &func->slot_count;
        capacity = &func->slot_capacity;
    }

    if (!grow((void **)slots, capacity, *count, sizeof(IrSlot)))
        return false;

    (*slots)[*count] = (IrSlot){name, slot_version(*slots, *count, name), type, 0};
    *out = (IrSlotRef){lowerer->scope_depth == 0, (uint32_t)(*count)++};
    return bind(lowerer, name, *out);
}

// a hidden slot in the current function, used when a value has to cross blocks
static bool hidden_slot(Lowerer *lowerer, Type type, IrSlotRef *out) {
    IrFunction *func = current_func(lowerer);
    Token name = {TOKEN_IDENTIFIER, ".tmp", 4, 0, 0};

    if (!grow((void **)&func->slots, &func->slot_capacity, func->slot_count, sizeof(IrSlot)))
        return false;

    func->slots[func->slot_count] = (IrSlot){name, slot_version(func->slots, func->slot_count, name), type, 0};
    *out = (IrSlotRef){false, (uint32_t)func->slot_count++};
    return true;
}

static IrOperand bool_operand(bool value) {
    IrOperand operand = {.kind = IR_OPERAND_BOOL, .type = TYPE_BOOL};
    operand.as.bool_value = value;
    return operand;
}

// the newest binding now holds an owned value, globals are never dropped so they get no flag
static bool own(Lowerer *lowerer, Type type) {
    Binding *binding = &lowerer->bindings[lowerer->binding_count - 1];
    if (!type_owned(type) || binding->ref.is_global)
        return true;

    binding->owned = true;
    return hidden_slot(lowerer, TYPE_BOOL, &binding->flag) &&
           emit(lowerer, (IrInstr){.op = IR_STORE, .slot = binding->flag, .a = bool_operand(true)});
}

static bool emit_drop_at(Lowerer *lowerer, IrOperand ptr) {
    return emit(lowerer, (IrInstr){.op = IR_DROP, .a = ptr});
}

static bool emit_addr(Lowerer *lowerer, IrSlotRef slot, Type type, IrOperand *out);

// drops the value in a binding if its flag says it is still there
static bool drop_binding(Lowerer *lowerer, const Binding *binding, Type type) {
    uint32_t drop_block;
    uint32_t next_block;
    IrInstr flag = {.op = IR_LOAD, .slot = binding->flag, .dst = new_temp(lowerer, TYPE_BOOL)};
    if (!emit(lowerer, flag) || !new_block(lowerer, &drop_block) || !new_block(lowerer, &next_block) ||
        !emit(lowerer, (IrInstr){.op = IR_BR, .a = flag.dst, .then_block = drop_block, .else_block = next_block}))
        return false;

    IrOperand ptr;
    lowerer->block = drop_block;
    if (!emit_addr(lowerer, binding->ref, type, &ptr) || !emit_drop_at(lowerer, ptr) ||
        !emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = next_block}))
        return false;

    lowerer->block = next_block;
    return true;
}

static Type slot_type(Lowerer *lowerer, IrSlotRef ref) {
    return ref.is_global ? lowerer->module->globals[ref.index].type : current_func(lowerer)->slots[ref.index].type;
}

static bool lower_stmt(Lowerer *lowerer, const AstStmt *stmt);

// the body only sees the names from before the defer, so the newer bindings are put aside meanwhile
static bool run_defer(Lowerer *lowerer, size_t index) {
    size_t count = lowerer->binding_count;
    size_t newer = count - index;
    Binding *saved = malloc(newer * sizeof(Binding));
    if (!saved)
        return false;

    memcpy(saved, &lowerer->bindings[index], newer * sizeof(Binding));
    lowerer->binding_count = index;
    bool ok = lower_stmt(lowerer, saved[0].defer);

    // the body may have grown the array, the saved ones go back on top
    memcpy(&lowerer->bindings[index], saved, newer * sizeof(Binding));
    lowerer->binding_count = count;
    free(saved);
    return ok;
}

// drops the owned bindings and runs the defers from mark on, newest first, when leaving their scope
static bool drop_from(Lowerer *lowerer, size_t mark) {
    for (size_t i = lowerer->binding_count; i > mark; i--) {
        // a defer that panics ends the path, nothing after it can run
        if (block_terminated(lowerer))
            return true;

        Binding binding = lowerer->bindings[i - 1];
        if (binding.defer && !run_defer(lowerer, i - 1))
            return false;
        if (binding.owned && !drop_binding(lowerer, &binding, slot_type(lowerer, binding.ref)))
            return false;
    }
    return true;
}

// sema already resolved every name, so this always finds one. a global counts only in its own file,
// and module.name only finds the globals of that module
static Binding find_in(Lowerer *lowerer, Token name, uint32_t file, bool only_globals) {
    for (size_t i = lowerer->binding_count; i > 0; i--) {
        Binding binding = lowerer->bindings[i - 1];
        bool global = binding.ref.is_global && !binding.defer;
        if ((global ? binding.module == file : !only_globals) && same_name(binding.name, name))
            return binding;
    }

    return (Binding){0};
}

static Binding find_binding(Lowerer *lowerer, Token name) {
    return find_in(lowerer, name, lowerer->file, false);
}

static Binding find_var(Lowerer *lowerer, const AstExpr *ident) {
    if (ident->as.ident.has_module)
        return find_in(lowerer, ident->as.ident.name, ident->as.ident.module_index, true);
    return find_binding(lowerer, ident->as.ident.name);
}

static bool is_ref(Lowerer *lowerer, const AstExpr *expr) {
    return expr->kind == AST_EXPR_IDENT && find_var(lowerer, expr).is_ref;
}

static bool lower_expr(Lowerer *lowerer, const AstExpr *expr, IrOperand *out);

static IrOp binary_op(TokenType op) {
    switch (op) {
        case TOKEN_PLUS: return IR_ADD;
        case TOKEN_MINUS: return IR_SUB;
        case TOKEN_STAR: return IR_MUL;
        case TOKEN_SLASH: return IR_DIV;
        case TOKEN_PERCENT: return IR_REM;
        case TOKEN_AMP: return IR_AND;
        case TOKEN_PIPE: return IR_OR;
        case TOKEN_CARET: return IR_XOR;
        case TOKEN_LESS_LESS: return IR_SHL;
        case TOKEN_GREATER_GREATER: return IR_SHR;
        case TOKEN_EQUAL_EQUAL: return IR_EQ;
        case TOKEN_BANG_EQUAL: return IR_NE;
        case TOKEN_LESS: return IR_LT;
        case TOKEN_LESS_EQUAL: return IR_LE;
        case TOKEN_GREATER: return IR_GT;
        default: return IR_GE;
    }
}

static bool is_named(Token name, const char *text) {
    return name.length == strlen(text) && memcmp(name.start, text, name.length) == 0;
}

static IrOperand int_operand(Type type, uint64_t value) {
    IrOperand operand = {.kind = IR_OPERAND_INT, .type = type};
    operand.as.int_value = value;
    return operand;
}

// an array knows its length at compile time, the argument still runs if it is a call
static bool lower_len(Lowerer *lowerer, const AstExpr *arg, IrOperand *out) {
    if (type_kind(arg->type) == TYPE_KIND_ARRAY) {
        IrOperand ignored;
        if (arg->kind != AST_EXPR_IDENT && !lower_expr(lowerer, arg, &ignored))
            return false;
        *out = int_operand(TYPE_INT, type_info(arg->type)->length);
        return true;
    }

    IrInstr len = {.op = IR_LEN};
    if (!lower_expr(lowerer, arg, &len.a))
        return false;
    len.dst = new_temp(lowerer, TYPE_INT);
    *out = len.dst;
    return emit(lowerer, len);
}

static bool lower_place(Lowerer *lowerer, const AstExpr *expr, IrOperand *out);
static bool lower_address(Lowerer *lowerer, const AstExpr *expr, IrOperand *out);
static bool lower_variant(Lowerer *lowerer, Type type, uint32_t variant, AstExpr *const *values, IrOperand *out);
static bool lower_try(Lowerer *lowerer, const AstExpr *expr, IrOperand *out);
static bool lower_field_move(Lowerer *lowerer, const AstExpr *expr, IrOperand *out);

// String's methods are c functions named after them
static const char *string_function(Token name) {
    static const char *const names[][2] = {
        {"new", "nili_string_new"},           {"from", "nili_string_from"},
        {"push", "nili_string_push"},         {"push_char", "nili_string_push_char"},
        {"contains", "nili_string_contains"}, {"find", "nili_string_find"},
        {"slice", "nili_string_slice"},       {"clone", "nili_string_clone"},
        {"chars", "nili_string_chars"},       {"bytes", "nili_string_bytes"},
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (is_named(name, names[i][0]))
            return names[i][1];
    }
    return NULL;
}

static const char *io_function(Token name) {
    static const char *const names[][2] = {
        {"read_line", "nili_read_line"}, {"read_file", "nili_read_file"}, {"write_file", "nili_write_file"},
        {"arg_count", "nili_arg_count"}, {"arg", "nili_arg"},
        {"parse_int", "nili_parse_int"}, {"parse_float", "nili_parse_float"}, {"from_c", "nili_string_from_c"},
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (is_named(name, names[i][0]))
            return names[i][1];
    }
    return NULL;
}

static bool read_field(Lowerer *lowerer, IrSlotRef slot, Type type, uint32_t field, Type field_type, IrOperand *out);
static bool drop_field(Lowerer *lowerer, IrSlotRef slot, Type type, uint32_t field, Type field_type);

// result = cond ? first : second, both already worked out
static bool choose(Lowerer *lowerer, IrOperand cond, IrOperand first, IrOperand second, Type type, IrOperand *out) {
    IrSlotRef result;
    uint32_t first_block;
    uint32_t second_block;
    uint32_t join;
    if (!hidden_slot(lowerer, type, &result) || !new_block(lowerer, &first_block) ||
        !new_block(lowerer, &second_block) || !new_block(lowerer, &join) ||
        !emit(lowerer, (IrInstr){.op = IR_BR, .a = cond, .then_block = first_block, .else_block = second_block}))
        return false;

    lowerer->block = first_block;
    if (!emit(lowerer, (IrInstr){.op = IR_STORE, .slot = result, .a = first}) ||
        !emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = join}))
        return false;
    lowerer->block = second_block;
    if (!emit(lowerer, (IrInstr){.op = IR_STORE, .slot = result, .a = second}) ||
        !emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = join}))
        return false;

    lowerer->block = join;
    IrInstr load = {.op = IR_LOAD, .slot = result, .dst = new_temp(lowerer, type)};
    *out = load.dst;
    return emit(lowerer, load);
}

// abs is x < 0 ? -x : x, min and max pick with one compare
static bool lower_math(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    const AstExpr *callee = expr->as.call.callee;
    Type type = expr->type;
    IrOperand a;
    IrOperand b = {.kind = IR_OPERAND_ZERO, .type = type};
    if (!lower_expr(lowerer, expr->as.call.args[0], &a))
        return false;
    if (expr->as.call.arg_count == 2 && !lower_expr(lowerer, expr->as.call.args[1], &b))
        return false;

    bool is_max = is_named(callee->as.ident.name, "max");
    IrInstr test = {.op = is_max ? IR_GT : IR_LT, .a = a, .b = b, .dst = new_temp(lowerer, TYPE_BOOL)};
    if (!emit(lowerer, test))
        return false;

    if (expr->as.call.arg_count == 2)
        return choose(lowerer, test.dst, a, b, type, out);

    // negating the smallest int overflows, the usual check panics there
    IrInstr neg = {.op = IR_NEG, .a = a, .dst = new_temp(lowerer, type), .line = callee->line, .column = callee->column};
    return emit(lowerer, neg) && choose(lowerer, test.dst, neg.dst, a, type, out);
}

static IrOperand message_operand(const char *text) {
    IrOperand operand = {.kind = IR_OPERAND_STR, .type = TYPE_STR};
    operand.as.str = (Token){TOKEN_STRING, text, strlen(text), 0, 0};
    return operand;
}

// the value goes into a hidden slot and its tag is compared with the variant asked for
static bool lower_helper(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    const AstExpr *callee = expr->as.call.callee;
    Type type = callee->as.field.base->type;
    const TypeInfo *info = type_info(type);
    uint32_t variant = expr->as.call.variant;

    IrInstr store = {.op = IR_STORE};
    IrOperand tag;
    if (!lower_expr(lowerer, callee->as.field.base, &store.a) || !hidden_slot(lowerer, type, &store.slot) ||
        !emit(lowerer, store) || !read_field(lowerer, store.slot, type, 0, TYPE_INT, &tag))
        return false;

    IrInstr test = {.op = IR_EQ, .a = tag, .b = int_operand(TYPE_INT, variant), .dst = new_temp(lowerer, TYPE_BOOL)};
    if (!emit(lowerer, test))
        return false;
    if (expr->as.call.helper == AST_HELPER_IS) {
        *out = test.dst;
        return true;
    }

    // the default is worked out before anything is picked, like any other argument
    IrSlotRef fallback;
    IrInstr keep = {.op = IR_STORE};
    bool has_default = expr->as.call.helper == AST_HELPER_UNWRAP_OR;
    if (has_default && (!lower_expr(lowerer, expr->as.call.args[0], &keep.a) ||
                        !hidden_slot(lowerer, expr->type, &keep.slot) || !emit(lowerer, keep)))
        return false;
    fallback = keep.slot;

    // only unwrap_or has two ends that meet again
    uint32_t good;
    uint32_t bad;
    uint32_t join = 0;
    IrSlotRef result = {0};
    if (!new_block(lowerer, &good) || !new_block(lowerer, &bad) ||
        (has_default && (!new_block(lowerer, &join) || !hidden_slot(lowerer, expr->type, &result))) ||
        !emit(lowerer, (IrInstr){.op = IR_BR, .a = test.dst, .then_block = good, .else_block = bad}))
        return false;

    IrInstr fail = {.op = IR_CALL, .is_builtin = true, .builtin = IR_BUILTIN_PANIC, .line = callee->line,
                    .column = callee->column, .arg_count = 1};
    lowerer->block = bad;
    if (!has_default) {
        if (!(fail.args = calloc(1, sizeof(IrOperand))))
            return false;
        fail.args[0] = message_operand(info->generic == TYPE_GENERIC_OPTION ? "called unwrap on None" : "called unwrap on Err");
        if (!emit(lowerer, fail)) {
            free(fail.args);
            return false;
        }
        if (!emit(lowerer, (IrInstr){.op = IR_UNREACHABLE}))
            return false;
    } else {
        // the default is kept, an Err value is let go
        IrInstr load = {.op = IR_LOAD, .slot = fallback, .dst = new_temp(lowerer, expr->type)};
        uint32_t other = 1 - variant;
        uint32_t err_field = 1 + info->variant_starts[other];
        bool drop_err = info->variant_sizes[other] > 0 && type_owned(info->field_types[info->variant_starts[other]]);
        if (!emit(lowerer, load) || (drop_err && !drop_field(lowerer, store.slot, type, err_field, info->error)) ||
            !emit(lowerer, (IrInstr){.op = IR_STORE, .slot = result, .a = load.dst}) ||
            !emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = join}))
            return false;
    }

    // the value inside is taken, an unused default is let go
    lowerer->block = good;
    IrOperand inside;
    IrOperand fallback_ptr;
    if (!read_field(lowerer, store.slot, type, 1 + info->variant_starts[variant], expr->type, &inside))
        return false;
    if (!has_default) {
        *out = inside;
        return true;
    }
    if (type_owned(expr->type) &&
        (!emit_addr(lowerer, fallback, expr->type, &fallback_ptr) || !emit_drop_at(lowerer, fallback_ptr)))
        return false;
    if (!emit(lowerer, (IrInstr){.op = IR_STORE, .slot = result, .a = inside}) ||
        !emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = join}))
        return false;

    lowerer->block = join;
    IrInstr load = {.op = IR_LOAD, .slot = result, .dst = new_temp(lowerer, expr->type)};
    *out = load.dst;
    return emit(lowerer, load);
}

// Vec.new() is an all zero vec, the rest are ops on the vec's address
static bool lower_vec(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    const AstExpr *callee = expr->as.call.callee;
    const AstExpr *base = callee->as.field.base;
    Token name = callee->as.field.name;
    IrInstr instr = {.line = callee->line, .column = callee->column};

    if (type_kind(base->type) != TYPE_KIND_VEC) {
        if (is_named(name, "new")) {
            *out = (IrOperand){.kind = IR_OPERAND_ZERO, .type = expr->type};
            return true;
        }
        instr.op = IR_VEC_FROM;
        instr.dst = new_temp(lowerer, expr->type);
        *out = instr.dst;
        return lower_expr(lowerer, expr->as.call.args[0], &instr.a) && emit(lowerer, instr);
    }

    static const struct {
        const char *name;
        IrOp op;
    } ops[] = {
        {"push", IR_VEC_PUSH},   {"pop", IR_VEC_POP},           {"insert", IR_VEC_INSERT}, {"remove", IR_VEC_REMOVE},
        {"clear", IR_VEC_CLEAR}, {"contains", IR_VEC_CONTAINS}, {"clone", IR_VEC_CLONE}, {"as_ptr", IR_VEC_PTR},
    };
    for (size_t i = 0; i < sizeof(ops) / sizeof(ops[0]); i++) {
        if (is_named(name, ops[i].name))
            instr.op = ops[i].op;
    }

    // the receiver comes first, then the arguments in order
    bool changes = instr.op != IR_VEC_CONTAINS && instr.op != IR_VEC_CLONE && instr.op != IR_VEC_PTR;
    if (changes ? !lower_place(lowerer, base, &instr.a) : !lower_address(lowerer, base, &instr.a))
        return false;
    if (expr->as.call.arg_count > 0 && !lower_expr(lowerer, expr->as.call.args[0], &instr.b))
        return false;
    if (expr->as.call.arg_count > 1 && !lower_expr(lowerer, expr->as.call.args[1], &instr.c))
        return false;

    if (expr->type != TYPE_VOID)
        instr.dst = new_temp(lowerer, expr->type);
    *out = instr.dst;
    return emit(lowerer, instr);
}

// p.read(), p.write(x) and p.offset(n), the pointer itself is a plain value
static bool lower_ptr(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    const AstExpr *callee = expr->as.call.callee;
    Token name = callee->as.field.name;
    IrInstr instr = {.op = is_named(name, "read") ? IR_PTR_READ : is_named(name, "write") ? IR_PTR_WRITE : IR_PTR_OFFSET};
    if (!lower_expr(lowerer, callee->as.field.base, &instr.a))
        return false;
    if (expr->as.call.arg_count > 0 && !lower_expr(lowerer, expr->as.call.args[0], &instr.b))
        return false;
    if (expr->type != TYPE_VOID)
        instr.dst = new_temp(lowerer, expr->type);
    *out = instr.dst;
    return emit(lowerer, instr);
}

// Map.new() is an all zero map, the methods are ops on the map's address
static bool lower_map(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    const AstExpr *callee = expr->as.call.callee;
    const AstExpr *base = callee->as.field.base;
    Token name = callee->as.field.name;
    IrInstr instr = {.line = callee->line, .column = callee->column};

    if (type_kind(base->type) != TYPE_KIND_MAP) {
        *out = (IrOperand){.kind = IR_OPERAND_ZERO, .type = expr->type};
        return true;
    }

    static const struct {
        const char *name;
        IrOp op;
    } ops[] = {
        {"insert", IR_MAP_INSERT}, {"get", IR_MAP_GET},   {"contains", IR_MAP_CONTAINS},
        {"remove", IR_MAP_REMOVE}, {"keys", IR_MAP_KEYS}, {"clear", IR_MAP_CLEAR},
    };
    for (size_t i = 0; i < sizeof(ops) / sizeof(ops[0]); i++) {
        if (is_named(name, ops[i].name))
            instr.op = ops[i].op;
    }

    bool changes = instr.op == IR_MAP_INSERT || instr.op == IR_MAP_REMOVE || instr.op == IR_MAP_CLEAR;
    if (changes ? !lower_place(lowerer, base, &instr.a) : !lower_address(lowerer, base, &instr.a))
        return false;
    if (expr->as.call.arg_count > 0 && !lower_expr(lowerer, expr->as.call.args[0], &instr.b))
        return false;
    if (expr->as.call.arg_count > 1 && !lower_expr(lowerer, expr->as.call.args[1], &instr.c))
        return false;

    if (expr->type != TYPE_VOID)
        instr.dst = new_temp(lowerer, expr->type);
    *out = instr.dst;
    return emit(lowerer, instr);
}

static Type wide_type(Type type) {
    if (type_is_float(type))
        return TYPE_FLOAT;
    if (type_is_integer(type))
        return type_is_signed(type) ? TYPE_INT : TYPE_UINT;
    return type;
}

static const char *to_string_function(Type type) {
    switch (type) {
        case TYPE_INT: return "nili_to_string_int";
        case TYPE_UINT: return "nili_to_string_uint";
        case TYPE_FLOAT: return "nili_to_string_float";
        case TYPE_BOOL: return "nili_to_string_bool";
        case TYPE_CHAR: return "nili_to_string_char";
        default: return "nili_string_from";
    }
}

static bool lower_call(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    const AstExpr *callee = expr->as.call.callee;
    const AstStmt *target = expr->as.call.target;
    IrInstr instr = {.op = IR_CALL, .line = callee->line, .column = callee->column};

    if (expr->as.call.is_variant)
        return lower_variant(lowerer, expr->type, expr->as.call.variant, expr->as.call.args, out);
    if (expr->as.call.helper == AST_HELPER_VEC)
        return lower_vec(lowerer, expr, out);
    if (expr->as.call.helper == AST_HELPER_MAP)
        return lower_map(lowerer, expr, out);
    if (expr->as.call.helper == AST_HELPER_PTR)
        return lower_ptr(lowerer, expr, out);
    if (expr->as.call.helper != AST_HELPER_NONE)
        return lower_helper(lowerer, expr, out);

    // a str or String starts with its pointer like a Vec, so as_ptr reads it the same way
    bool is_runtime = !target && callee->kind == AST_EXPR_FIELD;
    if (is_runtime && is_named(callee->as.field.name, "as_ptr")) {
        IrInstr ptr = {.op = IR_VEC_PTR, .dst = new_temp(lowerer, expr->type)};
        *out = ptr.dst;
        return lower_address(lowerer, callee->as.field.base, &ptr.a) && emit(lowerer, ptr);
    }

    // a String method, a mut self gets the string's address and anything else its value to read
    Type self_type = is_runtime ? callee->as.field.base->type : TYPE_UNKNOWN;
    bool runtime_self = self_type == TYPE_STRING || self_type == TYPE_STR;
    bool runtime_mut = false;
    if (is_runtime) {
        instr.is_builtin = true;
        instr.builtin = IR_BUILTIN_RUNTIME;
        instr.runtime = string_function(callee->as.field.name);
        runtime_mut = is_named(callee->as.field.name, "push") || is_named(callee->as.field.name, "push_char");
    } else if (!target) {
        Token name = callee->as.ident.name;
        if (is_named(name, "len"))
            return lower_len(lowerer, expr->as.call.args[0], out);
        if (is_named(name, "abs") || is_named(name, "min") || is_named(name, "max"))
            return lower_math(lowerer, expr, out);
        if (name.length > 9 && memcmp(name.start, "wrapping_", 9) == 0) {
            IrInstr wrap = {.op = is_named(name, "wrapping_add")   ? IR_WRAP_ADD
                                  : is_named(name, "wrapping_sub") ? IR_WRAP_SUB
                                                                   : IR_WRAP_MUL};
            if (!lower_expr(lowerer, expr->as.call.args[0], &wrap.a) || !lower_expr(lowerer, expr->as.call.args[1], &wrap.b))
                return false;
            wrap.dst = new_temp(lowerer, expr->type);
            *out = wrap.dst;
            return emit(lowerer, wrap);
        }

        if (is_named(name, "asm")) {
            size_t count = expr->as.call.arg_count - 2;
            IrInstr code = {.op = IR_ASM, .arg_count = count, .line = callee->line, .column = callee->column};
            if (!lower_expr(lowerer, expr->as.call.args[0], &code.a) || !lower_expr(lowerer, expr->as.call.args[1], &code.b) ||
                (count > 0 && !(code.args = calloc(count, sizeof(IrOperand)))))
                return false;
            bool ok = true;
            for (size_t i = 0; ok && i < count; i++)
                ok = lower_expr(lowerer, expr->as.call.args[i + 2], &code.args[i]);
            if (ok && expr->type != TYPE_VOID)
                code.dst = new_temp(lowerer, expr->type);
            *out = code.dst;
            if (!ok || !emit(lowerer, code)) {
                free(code.args);
                return false;
            }
            return true;
        }

        // an address becomes a pointer the same way a number changes its type
        if (is_named(name, "ptr_from")) {
            IrInstr convert = {.op = IR_CONVERT};
            if (!lower_expr(lowerer, expr->as.call.args[0], &convert.a))
                return false;
            convert.dst = new_temp(lowerer, expr->type);
            *out = convert.dst;
            return emit(lowerer, convert);
        }

        // a null pointer is the zero value of its type
        if (is_named(name, "is_null")) {
            IrInstr test = {.op = IR_EQ, .b = {.kind = IR_OPERAND_ZERO, .type = expr->as.call.args[0]->type}};
            if (!lower_expr(lowerer, expr->as.call.args[0], &test.a))
                return false;
            test.dst = new_temp(lowerer, TYPE_BOOL);
            *out = test.dst;
            return emit(lowerer, test);
        }

        if (is_named(name, "box")) {
            IrInstr box = {.op = IR_BOX, .line = callee->line, .column = callee->column};
            if (!lower_expr(lowerer, expr->as.call.args[0], &box.a))
                return false;
            box.dst = new_temp(lowerer, expr->type);
            *out = box.dst;
            return emit(lowerer, box);
        }
        instr.is_builtin = true;
        instr.builtin = is_named(name, "panic") ? IR_BUILTIN_PANIC : IR_BUILTIN_PRINT;
        if ((instr.runtime = io_function(name)))
            instr.builtin = IR_BUILTIN_RUNTIME;
        if (is_named(name, "to_string")) {
            instr.builtin = IR_BUILTIN_RUNTIME;
            instr.runtime = to_string_function(wide_type(expr->as.call.args[0]->type));
        }
    } else {
        instr.func = target->as.func_decl.id;
    }

    // a method's receiver is its first argument, by address for mut self
    bool has_self = (target && target->as.func_decl.has_self) || runtime_self;
    size_t arg_count = expr->as.call.arg_count + has_self;
    if (arg_count > 0 && !(instr.args = calloc(arg_count, sizeof(IrOperand))))
        return false;
    instr.arg_count = arg_count;

    bool ok = true;
    if (has_self) {
        const AstExpr *receiver = callee->as.field.base;
        bool by_address = runtime_self ? runtime_mut : target->as.func_decl.self_mutable;
        if (!runtime_self && target->as.func_decl.self_ref)
            ok = lower_address(lowerer, receiver, &instr.args[0]);
        else
            ok = by_address ? lower_place(lowerer, receiver, &instr.args[0]) : lower_expr(lowerer, receiver, &instr.args[0]);
    }

    for (size_t i = 0; ok && i < expr->as.call.arg_count; i++)
        ok = lower_expr(lowerer, expr->as.call.args[i], &instr.args[i + has_self]);

    // the runtime turns 64 bit numbers into text, smaller ones are widened first
    IrOperand *first = arg_count > 0 ? &instr.args[0] : NULL;
    if (ok && first && !target && callee->kind == AST_EXPR_IDENT && is_named(callee->as.ident.name, "to_string") && wide_type(first->type) != first->type) {
        IrInstr widen = {.op = IR_CONVERT, .a = *first, .dst = new_temp(lowerer, wide_type(first->type))};
        ok = emit(lowerer, widen);
        *first = widen.dst;
    }

    instr.dst = expr->type == TYPE_VOID ? (IrOperand){0} : new_temp(lowerer, expr->type);
    if (!ok || !emit(lowerer, instr)) {
        free(instr.args);
        return false;
    }

    *out = instr.dst;

    // builtins and str parameters only read a String, so one made just for the call is let go after it
    bool reads = !instr.is_builtin || instr.builtin != IR_BUILTIN_PANIC;
    for (size_t i = 0; reads && i < expr->as.call.arg_count; i++) {
        const AstExpr *arg = expr->as.call.args[i];
        IrInstr keep = {.op = IR_STORE, .a = instr.args[i + has_self]};
        IrOperand ptr;
        bool fresh = arg->kind == AST_EXPR_CALL || (arg->kind == AST_EXPR_UNARY && arg->as.unary.op == TOKEN_QUESTION);
        if (!fresh || arg->type != TYPE_STRING)
            continue;
        if (target && target->as.func_decl.params[i].resolved_type != TYPE_STR)
            continue;
        if (!hidden_slot(lowerer, arg->type, &keep.slot) || !emit(lowerer, keep) ||
            !emit_addr(lowerer, keep.slot, arg->type, &ptr) || !emit_drop_at(lowerer, ptr))
            return false;
    }

    // nothing after a real panic runs, so the block ends here
    if (instr.is_builtin && instr.builtin == IR_BUILTIN_PANIC)
        return emit(lowerer, (IrInstr){.op = IR_UNREACHABLE});
    return true;
}

// the right side only runs when the left one does not decide the result
static bool lower_logical(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    bool is_and = expr->as.binary.op == TOKEN_AND_AND;
    IrSlotRef result;
    IrInstr store = {.op = IR_STORE};
    uint32_t right_block;
    uint32_t end_block;

    if (!hidden_slot(lowerer, TYPE_BOOL, &result) ||
        !lower_expr(lowerer, expr->as.binary.left, &store.a))
        return false;

    store.slot = result;
    if (!emit(lowerer, store) || !new_block(lowerer, &right_block) || !new_block(lowerer, &end_block))
        return false;

    IrInstr br = {.op = IR_BR, .a = store.a};
    br.then_block = is_and ? right_block : end_block;
    br.else_block = is_and ? end_block : right_block;
    if (!emit(lowerer, br))
        return false;

    lowerer->block = right_block;
    if (!lower_expr(lowerer, expr->as.binary.right, &store.a) || !emit(lowerer, store) ||
        !emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = end_block}))
        return false;

    lowerer->block = end_block;
    IrInstr load = {.op = IR_LOAD, .slot = result, .dst = new_temp(lowerer, TYPE_BOOL)};
    *out = load.dst;
    return emit(lowerer, load);
}

static bool lower_address(Lowerer *lowerer, const AstExpr *expr, IrOperand *out);

// arrays are reached through their address, a slice already is one
static bool lower_sequence(Lowerer *lowerer, const AstExpr *base, IrOperand *out) {
    if (type_kind(base->type) == TYPE_KIND_SLICE)
        return lower_expr(lowerer, base, out);
    return lower_address(lowerer, base, out);
}

static bool emit_addr(Lowerer *lowerer, IrSlotRef slot, Type type, IrOperand *out) {
    Type ptr = type_ptr(type);
    if (ptr == TYPE_UNKNOWN)
        return false;

    IrInstr instr = {.op = IR_ADDR, .slot = slot, .dst = new_temp(lowerer, ptr)};
    *out = instr.dst;
    return emit(lowerer, instr);
}

// the address of a variable or of an element or field inside one
static bool lower_place(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    if (expr->kind == AST_EXPR_IDENT) {
        Binding binding = find_var(lowerer, expr);
        if (!binding.is_ref)
            return emit_addr(lowerer, binding.ref, expr->type, out);

        Type ptr = type_ptr(expr->type);
        IrInstr load = {.op = IR_LOAD, .slot = binding.ref, .dst = new_temp(lowerer, ptr)};
        *out = load.dst;
        return ptr != TYPE_UNKNOWN && emit(lowerer, load);
    }

    // a box or a reference already is the address of the value inside
    if (expr->kind == AST_EXPR_DEREF)
        return lower_expr(lowerer, expr->as.deref.operand, out);

    Type ptr = type_ptr(expr->type);
    if (expr->kind == AST_EXPR_FIELD) {
        IrInstr instr = {.op = IR_FIELD, .b = int_operand(TYPE_INT, expr->as.field.index)};
        if (ptr == TYPE_UNKNOWN || !lower_address(lowerer, expr->as.field.base, &instr.a))
            return false;

        instr.dst = new_temp(lowerer, ptr);
        *out = instr.dst;
        return emit(lowerer, instr);
    }

    // a map finds the value for the key and panics when there is none
    if (type_kind(expr->as.index.base->type) == TYPE_KIND_MAP) {
        IrInstr at = {.op = IR_MAP_AT, .line = expr->line, .column = expr->column};
        if (ptr == TYPE_UNKNOWN || !lower_address(lowerer, expr->as.index.base, &at.a) ||
            !lower_expr(lowerer, expr->as.index.index, &at.b))
            return false;
        at.dst = new_temp(lowerer, ptr);
        *out = at.dst;
        return emit(lowerer, at);
    }

    IrInstr instr = {.op = IR_INDEX, .line = expr->line, .column = expr->column};
    if (ptr == TYPE_UNKNOWN ||
        !lower_sequence(lowerer, expr->as.index.base, &instr.a) ||
        !lower_expr(lowerer, expr->as.index.index, &instr.b))
        return false;

    instr.dst = new_temp(lowerer, ptr);
    *out = instr.dst;
    return emit(lowerer, instr);
}

// like lower_place, but any other value is first stored in a hidden slot so it has an address
static bool lower_address(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    if (expr->kind == AST_EXPR_IDENT || expr->kind == AST_EXPR_INDEX || expr->kind == AST_EXPR_FIELD ||
        expr->kind == AST_EXPR_DEREF)
        return lower_place(lowerer, expr, out);

    IrInstr store = {.op = IR_STORE};
    return lower_expr(lowerer, expr, &store.a) && hidden_slot(lowerer, expr->type, &store.slot) &&
           emit(lowerer, store) && emit_addr(lowerer, store.slot, expr->type, out);
}

// a left out start is 0 and a left out end is the length
static bool lower_slice(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    const AstExpr *base = expr->as.slice.base;
    IrInstr instr = {.op = IR_SLICE, .line = expr->line, .column = expr->column};

    if (!lower_sequence(lowerer, base, &instr.a))
        return false;

    instr.b = int_operand(TYPE_INT, 0);
    if (expr->as.slice.start && !lower_expr(lowerer, expr->as.slice.start, &instr.b))
        return false;

    if (expr->as.slice.end) {
        if (!lower_expr(lowerer, expr->as.slice.end, &instr.c))
            return false;
    } else if (type_kind(base->type) == TYPE_KIND_ARRAY) {
        instr.c = int_operand(TYPE_INT, type_info(base->type)->length);
    } else {
        IrInstr len = {.op = IR_LEN, .a = instr.a, .dst = new_temp(lowerer, TYPE_INT)};
        if (!emit(lowerer, len))
            return false;
        instr.c = len.dst;
    }

    instr.dst = new_temp(lowerer, expr->type);
    *out = instr.dst;
    return emit(lowerer, instr);
}

// the tag first, then this variant's values in its own spots and zero everywhere else
static bool lower_variant(Lowerer *lowerer, Type type, uint32_t variant, AstExpr *const *values, IrOperand *out) {
    const TypeInfo *info = type_info(type);
    IrInstr instr = {.op = IR_STRUCT, .arg_count = info->field_count + 1};
    if (!(instr.args = calloc(instr.arg_count, sizeof(IrOperand))))
        return false;

    instr.args[0] = int_operand(TYPE_INT, variant);
    for (size_t i = 0; i < info->field_count; i++)
        instr.args[i + 1] = (IrOperand){.kind = IR_OPERAND_ZERO, .type = info->field_types[i]};

    for (uint32_t i = 0; i < info->variant_sizes[variant]; i++) {
        if (!lower_expr(lowerer, values[i], &instr.args[1 + info->variant_starts[variant] + i])) {
            free(instr.args);
            return false;
        }
    }

    instr.dst = new_temp(lowerer, type);
    *out = instr.dst;
    if (!emit(lowerer, instr)) {
        free(instr.args);
        return false;
    }
    return true;
}

// fields run in source order but land in declaration order
static bool lower_struct(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    size_t count = expr->as.struct_lit.count;
    IrInstr instr = {.op = IR_STRUCT, .arg_count = count};

    if (count > 0 && !(instr.args = calloc(count, sizeof(IrOperand))))
        return false;

    for (size_t i = 0; i < count; i++) {
        const AstFieldInit *field = &expr->as.struct_lit.fields[i];
        if (!lower_expr(lowerer, field->value, &instr.args[field->index])) {
            free(instr.args);
            return false;
        }
    }

    instr.dst = new_temp(lowerer, expr->type);
    *out = instr.dst;
    if (!emit(lowerer, instr)) {
        free(instr.args);
        return false;
    }
    return true;
}

static bool lower_array(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    size_t count = expr->as.array.count;
    IrInstr instr = {.op = expr->as.array.is_repeat ? IR_FILL : IR_ARRAY};

    if (expr->as.array.is_repeat) {
        if (!lower_expr(lowerer, expr->as.array.items[0], &instr.a))
            return false;
    } else if (count > 0) {
        instr.args = calloc(count, sizeof(IrOperand));
        if (!instr.args)
            return false;
        instr.arg_count = count;

        for (size_t i = 0; i < count; i++) {
            if (!lower_expr(lowerer, expr->as.array.items[i], &instr.args[i])) {
                free(instr.args);
                return false;
            }
        }
    }

    instr.dst = new_temp(lowerer, expr->type);
    *out = instr.dst;
    if (!emit(lowerer, instr)) {
        free(instr.args);
        return false;
    }
    return true;
}

static bool lower_expr(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    switch (expr->kind) {
        case AST_EXPR_INT:
            *out = (IrOperand){.kind = IR_OPERAND_INT, .type = expr->type};
            lexer_int_value(expr->as.literal.token, &out->as.int_value);
            return true;

        case AST_EXPR_FLOAT:
            *out = (IrOperand){.kind = IR_OPERAND_FLOAT, .type = expr->type};
            out->as.float_value = lexer_float_value(expr->as.literal.token);
            return true;

        case AST_EXPR_STRING: {
            Token token = expr->as.literal.token;
            *out = (IrOperand){.kind = IR_OPERAND_STR, .type = TYPE_STR};
            out->as.str = token;
            out->as.str.start = token.start + 1;
            out->as.str.length = token.length - 2;
            return true;
        }

        case AST_EXPR_CHAR: {
            // the lexer already checked that the body is exactly one char
            Token token = expr->as.literal.token;
            uint32_t value = 0;
            lexer_decode_char(token.start + 1, token.length - 2, &value);
            *out = (IrOperand){.kind = IR_OPERAND_INT, .type = TYPE_CHAR};
            out->as.int_value = value;
            return true;
        }

        case AST_EXPR_BOOL:
            *out = (IrOperand){.kind = IR_OPERAND_BOOL, .type = TYPE_BOOL};
            out->as.bool_value = expr->as.literal.token.type == TOKEN_KW_TRUE;
            return true;

        case AST_EXPR_IDENT: {
            if (expr->as.ident.is_variant)
                return lower_variant(lowerer, expr->type, 0, NULL, out);

            if (is_ref(lowerer, expr)) {
                IrInstr read = {.op = IR_READ};
                if (!lower_place(lowerer, expr, &read.a))
                    return false;
                read.dst = new_temp(lowerer, expr->type);
                *out = read.dst;
                return emit(lowerer, read);
            }

            Binding binding = find_var(lowerer, expr);
            IrInstr instr = {.op = IR_LOAD, .slot = binding.ref};
            instr.dst = new_temp(lowerer, expr->type);
            *out = instr.dst;
            if (!emit(lowerer, instr))
                return false;

            // the value now belongs to someone else, so this variable must not drop it
            if (expr->as.ident.is_move && binding.owned)
                return emit(lowerer, (IrInstr){.op = IR_STORE, .slot = binding.flag, .a = bool_operand(false)});
            return true;
        }

        case AST_EXPR_UNARY: {
            if (expr->as.unary.op == TOKEN_QUESTION)
                return lower_try(lowerer, expr, out);

            // -literal becomes a constant, so the minimum int never goes through a negation
            if (expr->as.unary.op == TOKEN_MINUS && expr->as.unary.operand->kind == AST_EXPR_INT) {
                *out = (IrOperand){.kind = IR_OPERAND_INT, .type = expr->type};
                lexer_int_value(expr->as.unary.operand->as.literal.token, &out->as.int_value);
                out->as.int_value = 0 - out->as.int_value;
                return true;
            }

            IrInstr instr = {.op = expr->as.unary.op == TOKEN_BANG ? IR_NOT : IR_NEG,
                             .line = expr->line, .column = expr->column};
            if (!lower_expr(lowerer, expr->as.unary.operand, &instr.a))
                return false;
            instr.dst = new_temp(lowerer, expr->type);
            *out = instr.dst;
            return emit(lowerer, instr);
        }

        case AST_EXPR_BINARY: {
            if (expr->as.binary.op == TOKEN_AND_AND || expr->as.binary.op == TOKEN_PIPE_PIPE)
                return lower_logical(lowerer, expr, out);

            IrInstr instr = {.op = binary_op(expr->as.binary.op), .line = expr->line, .column = expr->column};
            if (!lower_expr(lowerer, expr->as.binary.left, &instr.a) ||
                !lower_expr(lowerer, expr->as.binary.right, &instr.b))
                return false;
            instr.dst = new_temp(lowerer, expr->type);
            *out = instr.dst;
            return emit(lowerer, instr);
        }

        case AST_EXPR_CALL:
            return lower_call(lowerer, expr, out);

        case AST_EXPR_SIZE_OF: {
            Token name = expr->as.size_of.name;
            IrInstr size = {.op = name.length == 7 ? IR_SIZE_OF : IR_ALIGN_OF, .dst = new_temp(lowerer, TYPE_UINT),
                            .a = {.kind = IR_OPERAND_ZERO, .type = expr->as.size_of.resolved}};
            *out = size.dst;
            return emit(lowerer, size);
        }

        case AST_EXPR_CAST: {
            if (expr->as.cast.func) {
                IrInstr addr = {.op = IR_FUNC_ADDR, .func = expr->as.cast.func->as.func_decl.id,
                                .dst = new_temp(lowerer, TYPE_UINT)};
                *out = addr.dst;
                return emit(lowerer, addr);
            }
            IrInstr instr = {.op = IR_CONVERT, .line = expr->line, .column = expr->column};
            if (!lower_expr(lowerer, expr->as.cast.value, &instr.a))
                return false;

            // a conversion to the same type is a no-op
            if (instr.a.type == expr->type) {
                *out = instr.a;
                return true;
            }

            instr.dst = new_temp(lowerer, expr->type);
            *out = instr.dst;
            return emit(lowerer, instr);
        }

        case AST_EXPR_ARRAY:
            return lower_array(lowerer, expr, out);

        case AST_EXPR_SLICE:
            return lower_slice(lowerer, expr, out);

        // a reference is the address of its place
        case AST_EXPR_REF:
            return lower_place(lowerer, expr->as.ref.operand, out);

        case AST_EXPR_DEREF: {
            IrInstr read = {.op = IR_READ};
            if (!lower_place(lowerer, expr, &read.a))
                return false;
            read.dst = new_temp(lowerer, expr->type);
            *out = read.dst;
            return emit(lowerer, read);
        }

        case AST_EXPR_STRUCT:
            return lower_struct(lowerer, expr, out);

        case AST_EXPR_FIELD:
            if (expr->as.field.is_variant)
                return lower_variant(lowerer, expr->type, expr->as.field.index, NULL, out);
            if (expr->as.field.is_move)
                return lower_field_move(lowerer, expr, out);
            // a field behind a raw pointer is only an address
            if (type_kind(expr->as.field.base->type) == TYPE_KIND_PTR) {
                IrInstr field = {.op = IR_FIELD, .b = int_operand(TYPE_INT, expr->as.field.index),
                                 .dst = new_temp(lowerer, expr->type)};
                *out = field.dst;
                return lower_expr(lowerer, expr->as.field.base, &field.a) && emit(lowerer, field);
            }
            // fall through, reading a field works like reading an element
        case AST_EXPR_INDEX: {
            IrInstr read = {.op = IR_READ};
            if (!lower_place(lowerer, expr, &read.a))
                return false;
            read.dst = new_temp(lowerer, expr->type);
            *out = read.dst;
            return emit(lowerer, read);
        }
    }

    return true;
}

static bool lower_stmt(Lowerer *lowerer, const AstStmt *stmt);

// a new value for a whole variable, an owned old one is dropped first
static bool store_var(Lowerer *lowerer, Binding binding, Type type, IrOperand value) {
    if (binding.owned && !drop_binding(lowerer, &binding, type))
        return false;

    // globals have no flag and always hold a value, an all zero box is fine to drop
    if (type_owned(type) && binding.ref.is_global) {
        IrOperand ptr;
        if (!emit_addr(lowerer, binding.ref, type, &ptr) || !emit_drop_at(lowerer, ptr))
            return false;
    }

    if (!emit(lowerer, (IrInstr){.op = IR_STORE, .slot = binding.ref, .a = value}))
        return false;
    return !binding.owned || emit(lowerer, (IrInstr){.op = IR_STORE, .slot = binding.flag, .a = bool_operand(true)});
}

static bool lower_var_decl(Lowerer *lowerer, const AstStmt *stmt) {
    IrInstr instr = {.op = IR_STORE};
    if (!lower_expr(lowerer, stmt->as.var_decl.value, &instr.a))
        return false;

    // `self = ...` in a mut self method writes to the caller's value
    Binding binding = find_binding(lowerer, stmt->as.var_decl.name);
    if (stmt->as.var_decl.is_assignment && binding.is_ref) {
        IrInstr write = {.op = IR_WRITE, .b = instr.a};
        AstExpr name = {.kind = AST_EXPR_IDENT, .type = stmt->as.var_decl.resolved_type};
        name.as.ident.name = stmt->as.var_decl.name;
        return lower_place(lowerer, &name, &write.a) && emit(lowerer, write);
    }

    if (stmt->as.var_decl.is_assignment)
        return store_var(lowerer, binding, stmt->as.var_decl.resolved_type, instr.a);

    // the value is lowered first so `mut x = x + 1` reads the outer x
    Type type = stmt->as.var_decl.resolved_type;
    if (!declare_slot(lowerer, stmt->as.var_decl.name, type, &instr.slot))
        return false;
    uint64_t align = 0;
    if (stmt->as.var_decl.align.length > 0)
        lexer_int_value(stmt->as.var_decl.align, &align);
    IrSlot *slots = instr.slot.is_global ? lowerer->module->globals : current_func(lowerer)->slots;
    slots[instr.slot.index].align = (uint32_t)align;
    return emit(lowerer, instr) && own(lowerer, type);
}

static IrOp compound_op(TokenType op) {
    switch (op) {
        case TOKEN_PLUS_EQUAL: return IR_ADD;
        case TOKEN_MINUS_EQUAL: return IR_SUB;
        case TOKEN_STAR_EQUAL: return IR_MUL;
        case TOKEN_SLASH_EQUAL: return IR_DIV;
        case TOKEN_AMP_EQUAL: return IR_AND;
        case TOKEN_PIPE_EQUAL: return IR_OR;
        case TOKEN_CARET_EQUAL: return IR_XOR;
        case TOKEN_LESS_LESS_EQUAL: return IR_SHL;
        case TOKEN_GREATER_GREATER_EQUAL: return IR_SHR;
        default: return IR_REM;
    }
}

// the value runs first, then the target is read for compound ops
static bool lower_assign(Lowerer *lowerer, const AstStmt *stmt) {
    const AstExpr *target = stmt->as.assign.target;
    bool is_var = target->kind == AST_EXPR_IDENT && !is_ref(lowerer, target);
    IrOperand value;
    IrOperand ptr = {0};

    if (!lower_expr(lowerer, stmt->as.assign.value, &value))
        return false;
    if (!is_var && !lower_place(lowerer, target, &ptr))
        return false;

    IrInstr store = {.op = IR_WRITE, .a = ptr};
    IrInstr load = {.op = IR_READ, .a = ptr};
    if (is_var) {
        store = (IrInstr){.op = IR_STORE, .slot = find_var(lowerer, target).ref};
        load = (IrInstr){.op = IR_LOAD, .slot = store.slot};
    }

    // a store keeps its value in a, a write in b
    IrOperand *stored = is_var ? &store.a : &store.b;

    if (stmt->as.assign.op == TOKEN_EQUAL && is_var)
        return store_var(lowerer, find_var(lowerer, target), target->type, value);

    if (stmt->as.assign.op == TOKEN_EQUAL) {
        // a part of a value always holds something, so an owned one is dropped before it is replaced
        if (type_owned(target->type) && !emit_drop_at(lowerer, ptr))
            return false;
        *stored = value;
        return emit(lowerer, store);
    }

    load.dst = new_temp(lowerer, target->type);
    IrInstr op = {.op = compound_op(stmt->as.assign.op), .a = load.dst, .b = value,
                  .line = stmt->line, .column = stmt->column};
    op.dst = new_temp(lowerer, target->type);
    *stored = op.dst;

    return emit(lowerer, load) && emit(lowerer, op) && emit(lowerer, store);
}

static bool lower_block(Lowerer *lowerer, const AstStmt *stmt) {
    size_t mark = lowerer->binding_count;
    lowerer->scope_depth++;

    bool ok = true;
    for (size_t i = 0; ok && i < stmt->as.block.count; i++)
        ok = lower_stmt(lowerer, stmt->as.block.stmts[i]);

    if (ok && !block_terminated(lowerer))
        ok = drop_from(lowerer, mark);

    lowerer->scope_depth--;
    lowerer->binding_count = mark;
    return ok;
}

static bool lower_if(Lowerer *lowerer, const AstStmt *stmt) {
    IrInstr br = {.op = IR_BR};
    if (!lower_expr(lowerer, stmt->as.if_stmt.condition, &br.a))
        return false;

    uint32_t then_block;
    uint32_t merge_block;
    uint32_t else_block;

    if (!new_block(lowerer, &then_block))
        return false;
    if (stmt->as.if_stmt.else_branch && !new_block(lowerer, &else_block))
        return false;
    if (!new_block(lowerer, &merge_block))
        return false;
    if (!stmt->as.if_stmt.else_branch)
        else_block = merge_block;

    br.then_block = then_block;
    br.else_block = else_block;
    if (!emit(lowerer, br))
        return false;

    IrInstr jmp = {.op = IR_JMP, .then_block = merge_block};

    lowerer->block = then_block;
    if (!lower_stmt(lowerer, stmt->as.if_stmt.then_branch))
        return false;
    if (!block_terminated(lowerer) && !emit(lowerer, jmp))
        return false;

    if (stmt->as.if_stmt.else_branch) {
        lowerer->block = else_block;
        if (!lower_stmt(lowerer, stmt->as.if_stmt.else_branch))
            return false;
        if (!block_terminated(lowerer) && !emit(lowerer, jmp))
            return false;
    }

    lowerer->block = merge_block;
    return true;
}

static bool push_loop(Lowerer *lowerer, uint32_t continue_block, uint32_t break_block) {
    if (!grow((void **)&lowerer->loops, &lowerer->loop_capacity, lowerer->loop_count, sizeof(Loop)))
        return false;

    lowerer->loops[lowerer->loop_count++] = (Loop){continue_block, break_block, lowerer->binding_count};
    return true;
}

static bool lower_while(Lowerer *lowerer, const AstStmt *stmt) {
    uint32_t cond_block;
    uint32_t body_block;
    uint32_t exit_block;

    if (!new_block(lowerer, &cond_block) || !new_block(lowerer, &body_block) || !new_block(lowerer, &exit_block))
        return false;

    if (!emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = cond_block}))
        return false;

    lowerer->block = cond_block;
    IrInstr br = {.op = IR_BR, .then_block = body_block, .else_block = exit_block};
    if (!lower_expr(lowerer, stmt->as.while_stmt.condition, &br.a) || !emit(lowerer, br))
        return false;

    if (!push_loop(lowerer, cond_block, exit_block))
        return false;

    lowerer->block = body_block;
    bool ok = lower_stmt(lowerer, stmt->as.while_stmt.body);
    lowerer->loop_count--;

    if (!ok)
        return false;
    if (!block_terminated(lowerer) && !emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = cond_block}))
        return false;

    lowerer->block = exit_block;
    return true;
}

// the end is kept in a hidden slot because temps never cross blocks.
// an inclusive range stops before stepping past its end, so ..=max does not wrap
static bool lower_for(Lowerer *lowerer, const AstStmt *stmt) {
    Type type = stmt->as.for_stmt.start->type;
    IrOperand start;
    IrOperand end;
    IrSlotRef end_slot;
    IrSlotRef var_slot;

    if (!lower_expr(lowerer, stmt->as.for_stmt.start, &start) ||
        !lower_expr(lowerer, stmt->as.for_stmt.end, &end) ||
        !hidden_slot(lowerer, type, &end_slot))
        return false;

    size_t mark = lowerer->binding_count;
    lowerer->scope_depth++;
    bool ok = declare_slot(lowerer, stmt->as.for_stmt.var, type, &var_slot);
    lowerer->scope_depth--;

    // only ..= needs a step block that checks for the end before adding one
    bool inclusive = stmt->as.for_stmt.inclusive;
    uint32_t cond_block, body_block, step_block, inc_block, exit_block;
    ok = ok && new_block(lowerer, &cond_block) && new_block(lowerer, &body_block) &&
         (!inclusive || new_block(lowerer, &step_block)) && new_block(lowerer, &inc_block) &&
         new_block(lowerer, &exit_block) &&
         emit(lowerer, (IrInstr){.op = IR_STORE, .slot = end_slot, .a = end}) &&
         emit(lowerer, (IrInstr){.op = IR_STORE, .slot = var_slot, .a = start}) &&
         emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = cond_block});
    if (!ok)
        return false;
    if (!inclusive)
        step_block = inc_block;

    lowerer->block = cond_block;
    IrInstr load_var = {.op = IR_LOAD, .slot = var_slot, .dst = new_temp(lowerer, type)};
    IrInstr load_end = {.op = IR_LOAD, .slot = end_slot, .dst = new_temp(lowerer, type)};
    IrInstr compare = {.op = stmt->as.for_stmt.inclusive ? IR_LE : IR_LT, .a = load_var.dst, .b = load_end.dst};
    compare.dst = new_temp(lowerer, TYPE_BOOL);
    if (!emit(lowerer, load_var) || !emit(lowerer, load_end) || !emit(lowerer, compare) ||
        !emit(lowerer, (IrInstr){.op = IR_BR, .a = compare.dst, .then_block = body_block, .else_block = exit_block}))
        return false;

    lowerer->block = body_block;
    lowerer->scope_depth++;
    ok = push_loop(lowerer, step_block, exit_block) && lower_stmt(lowerer, stmt->as.for_stmt.body);
    lowerer->loop_count--;
    lowerer->scope_depth--;
    lowerer->binding_count = mark;
    if (!ok)
        return false;
    if (!block_terminated(lowerer) && !emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = step_block}))
        return false;

    if (inclusive) {
        lowerer->block = step_block;
        load_var.dst = new_temp(lowerer, type);
        load_end.dst = new_temp(lowerer, type);
        IrInstr at_end = {.op = IR_EQ, .a = load_var.dst, .b = load_end.dst, .dst = new_temp(lowerer, TYPE_BOOL)};
        if (!emit(lowerer, load_var) || !emit(lowerer, load_end) || !emit(lowerer, at_end) ||
            !emit(lowerer, (IrInstr){.op = IR_BR, .a = at_end.dst, .then_block = exit_block, .else_block = inc_block}))
            return false;
    }

    lowerer->block = inc_block;
    IrOperand one = {.kind = IR_OPERAND_INT, .type = type};
    one.as.int_value = 1;
    IrInstr reload = {.op = IR_LOAD, .slot = var_slot, .dst = new_temp(lowerer, type)};
    IrInstr add = {.op = IR_ADD, .a = reload.dst, .b = one, .dst = new_temp(lowerer, type)};
    if (!emit(lowerer, reload) || !emit(lowerer, add) ||
        !emit(lowerer, (IrInstr){.op = IR_STORE, .slot = var_slot, .a = add.dst}) ||
        !emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = cond_block}))
        return false;

    lowerer->block = exit_block;
    return true;
}

// reads field `field` of the value in slot, field 0 of an enum is its tag
static bool read_field(Lowerer *lowerer, IrSlotRef slot, Type type, uint32_t field, Type field_type, IrOperand *out) {
    IrOperand base;
    Type ptr = type_ptr(field_type);
    if (ptr == TYPE_UNKNOWN || !emit_addr(lowerer, slot, type, &base))
        return false;

    IrInstr step = {.op = IR_FIELD, .a = base, .b = int_operand(TYPE_INT, field), .dst = new_temp(lowerer, ptr)};
    IrInstr read = {.op = IR_READ, .a = step.dst, .dst = new_temp(lowerer, field_type)};
    *out = read.dst;
    return emit(lowerer, step) && emit(lowerer, read);
}

static bool drop_field(Lowerer *lowerer, IrSlotRef slot, Type type, uint32_t field, Type field_type) {
    IrInstr step = {.op = IR_FIELD, .b = int_operand(TYPE_INT, field)};
    Type ptr = type_ptr(field_type);
    if (ptr == TYPE_UNKNOWN || !emit_addr(lowerer, slot, type, &step.a))
        return false;

    step.dst = new_temp(lowerer, ptr);
    return emit(lowerer, step) && emit_drop_at(lowerer, step.dst);
}

// the address of a field of the matched value, which is in slot or, by_ref, behind the reference in slot
static bool match_field(Lowerer *lowerer, IrSlotRef slot, Type type, bool by_ref, uint32_t field, Type address,
                        IrOperand *out) {
    IrInstr step = {.op = IR_FIELD, .b = int_operand(TYPE_INT, field)};
    if (address == TYPE_UNKNOWN)
        return false;
    if (by_ref) {
        IrInstr load = {.op = IR_LOAD, .slot = slot, .dst = new_temp(lowerer, type)};
        if (!emit(lowerer, load))
            return false;
        step.a = load.dst;
    } else if (!emit_addr(lowerer, slot, type, &step.a)) {
        return false;
    }
    step.dst = new_temp(lowerer, address);
    *out = step.dst;
    return emit(lowerer, step);
}

// a binding through a reference: a copy of a plain value, the inside of a box, or the address of anything else owned
static bool lent_field(Lowerer *lowerer, IrSlotRef slot, Type type, uint32_t field, Type field_type, IrOperand *out) {
    const TypeInfo *info = type_info(field_type);
    bool is_box = info && info->kind == TYPE_KIND_BOX;
    if (type_owned(field_type) && !is_box)
        return match_field(lowerer, slot, type, true, field, type_ref(field_type, false), out);

    Type read_type = is_box ? type_ref(info->elem, false) : field_type;
    IrInstr read = {.op = IR_READ};
    if (read_type == TYPE_UNKNOWN || !match_field(lowerer, slot, type, true, field, type_ptr(field_type), &read.a))
        return false;
    read.dst = new_temp(lowerer, read_type);
    *out = read.dst;
    return emit(lowerer, read);
}

// moving a field out takes the whole variable: its other owned fields go now and the variable is not dropped later
static bool lower_field_move(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    IrInstr read = {.op = IR_READ};
    if (!lower_place(lowerer, expr, &read.a))
        return false;
    read.dst = new_temp(lowerer, expr->type);
    *out = read.dst;
    if (!emit(lowerer, read))
        return false;

    const AstExpr *part = expr;
    for (; part->kind == AST_EXPR_FIELD; part = part->as.field.base) {
        const AstExpr *base = part->as.field.base;
        const TypeInfo *info = type_info(base->type);
        for (uint32_t k = 0; k < info->field_count; k++) {
            if (k == part->as.field.index || !type_owned(info->field_types[k]))
                continue;
            IrInstr step = {.op = IR_FIELD, .b = int_operand(TYPE_INT, k)};
            Type ptr = type_ptr(info->field_types[k]);
            if (ptr == TYPE_UNKNOWN || !lower_place(lowerer, base, &step.a))
                return false;
            step.dst = new_temp(lowerer, ptr);
            if (!emit(lowerer, step) || !emit_drop_at(lowerer, step.dst))
                return false;
        }
    }

    Binding binding = find_var(lowerer, part);
    if (!binding.owned)
        return true;
    return emit(lowerer, (IrInstr){.op = IR_STORE, .slot = binding.flag, .a = bool_operand(false)});
}

// x? goes on with what is inside a Some or Ok, and returns a None or an Err with its error moved over
static bool lower_try(Lowerer *lowerer, const AstExpr *expr, IrOperand *out) {
    const AstExpr *operand = expr->as.unary.operand;
    const TypeInfo *info = type_info(operand->type);
    bool is_option = info->generic == TYPE_GENERIC_OPTION;
    // the variants are None, Some and Ok, Err
    uint32_t good = is_option ? 1 : 0;
    IrInstr store = {.op = IR_STORE};
    IrOperand tag;
    uint32_t fail_block;
    uint32_t ok_block;

    if (!lower_expr(lowerer, operand, &store.a) || !hidden_slot(lowerer, operand->type, &store.slot) ||
        !emit(lowerer, store) || !read_field(lowerer, store.slot, operand->type, 0, TYPE_INT, &tag) ||
        !new_block(lowerer, &fail_block) || !new_block(lowerer, &ok_block))
        return false;

    IrInstr test = {.op = IR_EQ, .a = tag, .b = int_operand(TYPE_INT, good), .dst = new_temp(lowerer, TYPE_BOOL)};
    if (!emit(lowerer, test) ||
        !emit(lowerer, (IrInstr){.op = IR_BR, .a = test.dst, .then_block = ok_block, .else_block = fail_block}))
        return false;

    lowerer->block = fail_block;
    Type ret_type = current_func(lowerer)->return_type;
    const TypeInfo *ret = type_info(ret_type);
    IrInstr back = {.op = IR_STRUCT, .arg_count = ret->field_count + 1};
    if (!(back.args = calloc(back.arg_count, sizeof(IrOperand))))
        return false;
    back.args[0] = int_operand(TYPE_INT, is_option ? 0 : 1);
    for (size_t i = 0; i < ret->field_count; i++)
        back.args[i + 1] = (IrOperand){.kind = IR_OPERAND_ZERO, .type = ret->field_types[i]};
    if (!is_option && !read_field(lowerer, store.slot, operand->type, 1 + info->variant_starts[1], info->error,
                                  &back.args[1 + ret->variant_starts[1]])) {
        free(back.args);
        return false;
    }
    back.dst = new_temp(lowerer, ret_type);
    if (!emit(lowerer, back)) {
        free(back.args);
        return false;
    }
    if (!drop_from(lowerer, lowerer->func_mark) || !emit(lowerer, (IrInstr){.op = IR_RET, .a = back.dst}))
        return false;

    lowerer->block = ok_block;
    return read_field(lowerer, store.slot, operand->type, 1 + info->variant_starts[good], info->elem, out);
}

// the value is copied into a hidden slot once, then a chain of tag tests picks the arm.
// the last arm needs no test because sema made sure the match covers everything.
// by_ref keeps the reference instead and the arms look through it
static bool lower_match(Lowerer *lowerer, const AstStmt *stmt) {
    const AstExpr *value = stmt->as.match.value;
    bool by_ref = stmt->as.match.by_ref;
    const TypeInfo *info = type_info(by_ref ? type_info(value->type)->elem : value->type);
    size_t count = stmt->as.match.count;
    IrInstr store = {.op = IR_STORE};
    uint32_t end_block;

    if (!lower_expr(lowerer, value, &store.a) || !hidden_slot(lowerer, value->type, &store.slot) ||
        !emit(lowerer, store) || !new_block(lowerer, &end_block))
        return false;

    // an enum without variants has no values, so nothing can reach here
    if (count == 0) {
        bool ok = emit(lowerer, (IrInstr){.op = IR_UNREACHABLE});
        lowerer->block = end_block;
        return ok;
    }

    uint32_t *arm_blocks = calloc(count, sizeof(uint32_t));
    bool ok = arm_blocks != NULL;
    for (size_t i = 0; ok && i < count; i++)
        ok = new_block(lowerer, &arm_blocks[i]);

    for (size_t i = 0; ok && i < count; i++) {
        const AstMatchArm *arm = &stmt->as.match.arms[i];
        if (arm->is_wildcard || i == count - 1) {
            ok = emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = arm_blocks[i]});
            break;
        }

        uint32_t next_block = 0;
        IrInstr read_tag = {.op = IR_READ};
        IrInstr test = {.op = IR_EQ, .b = int_operand(TYPE_INT, arm->variant_index)};
        ok = match_field(lowerer, store.slot, value->type, by_ref, 0, type_ptr(TYPE_INT), &read_tag.a);
        read_tag.dst = new_temp(lowerer, TYPE_INT);
        ok = ok && emit(lowerer, read_tag) && new_block(lowerer, &next_block);
        test.a = read_tag.dst;
        test.dst = new_temp(lowerer, TYPE_BOOL);
        ok = ok && emit(lowerer, test) &&
             emit(lowerer, (IrInstr){.op = IR_BR, .a = test.dst, .then_block = arm_blocks[i], .else_block = next_block});
        lowerer->block = next_block;
    }

    for (size_t i = 0; ok && i < count; i++) {
        const AstMatchArm *arm = &stmt->as.match.arms[i];
        size_t mark = lowerer->binding_count;
        lowerer->block = arm_blocks[i];
        lowerer->scope_depth++;

        // the matched value was moved in, so bindings take its parts and the rest is dropped here
        IrOperand whole;
        if (ok && !by_ref && arm->is_wildcard && type_owned(value->type))
            ok = emit_addr(lowerer, store.slot, value->type, &whole) && emit_drop_at(lowerer, whole);

        uint32_t start = arm->is_wildcard ? 0 : info->variant_starts[arm->variant_index];
        for (size_t b = 0; ok && b < arm->binding_count; b++) {
            Token name = arm->bindings[b];
            Type type = info->field_types[start + b];
            uint32_t field = (uint32_t)(1 + start + b);

            if (name.length == 1 && name.start[0] == '_') {
                if (!by_ref && type_owned(type))
                    ok = drop_field(lowerer, store.slot, value->type, field, type);
                continue;
            }

            // a lent binding owns nothing, so it is never dropped
            if (by_ref) {
                IrInstr bind_store = {.op = IR_STORE};
                ok = lent_field(lowerer, store.slot, value->type, field, type, &bind_store.a) &&
                     declare_slot(lowerer, name, bind_store.a.type, &bind_store.slot) && emit(lowerer, bind_store);
                continue;
            }

            IrInstr bind_store = {.op = IR_STORE};
            ok = read_field(lowerer, store.slot, value->type, field, type, &bind_store.a) &&
                 declare_slot(lowerer, name, type, &bind_store.slot) && emit(lowerer, bind_store) &&
                 own(lowerer, type);
        }

        ok = ok && lower_stmt(lowerer, arm->body);
        if (ok && !block_terminated(lowerer))
            ok = drop_from(lowerer, mark);
        lowerer->scope_depth--;
        lowerer->binding_count = mark;
        if (ok && !block_terminated(lowerer))
            ok = emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = end_block});
    }

    free(arm_blocks);
    lowerer->block = end_block;
    return ok;
}

static bool lower_jump(Lowerer *lowerer, const AstStmt *stmt) {
    Loop loop = lowerer->loops[lowerer->loop_count - 1];
    uint32_t target = stmt->kind == AST_STMT_BREAK ? loop.break_block : loop.continue_block;
    return drop_from(lowerer, loop.binding_mark) && emit(lowerer, (IrInstr){.op = IR_JMP, .then_block = target});
}

static bool lower_stmt(Lowerer *lowerer, const AstStmt *stmt) {
    switch (stmt->kind) {
        case AST_STMT_VAR_DECL:
            return lower_var_decl(lowerer, stmt);

        case AST_STMT_FUNC_DECL:
        case AST_STMT_STRUCT_DECL:
        case AST_STMT_ENUM_DECL:
        case AST_STMT_IMPL:
        case AST_STMT_IMPORT:
            // top level only, functions are handled by lower_func and types need no code
            return true;

        case AST_STMT_MATCH:
            return lower_match(lowerer, stmt);

        case AST_STMT_IF:
            return lower_if(lowerer, stmt);

        case AST_STMT_WHILE:
            return lower_while(lowerer, stmt);

        case AST_STMT_FOR:
            return lower_for(lowerer, stmt);

        case AST_STMT_DEFER:
            if (!grow((void **)&lowerer->bindings, &lowerer->binding_capacity, lowerer->binding_count, sizeof(Binding)))
                return false;
            lowerer->bindings[lowerer->binding_count++] = (Binding){.defer = stmt->as.defer.body};
            return true;

        case AST_STMT_IKWID:
            return lower_stmt(lowerer, stmt->as.ikwid.body);

        case AST_STMT_BREAK:
        case AST_STMT_CONTINUE:
            return lower_jump(lowerer, stmt);

        case AST_STMT_ASSIGN:
            return lower_assign(lowerer, stmt);

        case AST_STMT_RETURN: {
            // the value is worked out first, it may move a local that would be dropped otherwise
            IrInstr instr = {.op = IR_RET};
            if (stmt->as.ret.value && !lower_expr(lowerer, stmt->as.ret.value, &instr.a))
                return false;
            return drop_from(lowerer, lowerer->func_mark) && emit(lowerer, instr);
        }

        case AST_STMT_EXPR: {
            // an owned result nobody keeps is dropped right away
            const AstExpr *expr = stmt->as.expr.expr;
            IrInstr store = {.op = IR_STORE};
            IrOperand ptr;
            if (!lower_expr(lowerer, expr, &store.a))
                return false;
            if (!type_owned(expr->type))
                return true;
            return hidden_slot(lowerer, expr->type, &store.slot) && emit(lowerer, store) &&
                   emit_addr(lowerer, store.slot, expr->type, &ptr) && emit_drop_at(lowerer, ptr);
        }

        case AST_STMT_BLOCK:
            return lower_block(lowerer, stmt);
    }

    return true;
}

static bool finish_func(Lowerer *lowerer) {
    if (block_terminated(lowerer))
        return true;

    // sema made sure non void functions return on every path
    IrOp op = current_func(lowerer)->return_type == TYPE_VOID ? IR_RET : IR_UNREACHABLE;
    return emit(lowerer, (IrInstr){.op = op});
}

static bool lower_func(Lowerer *lowerer, const AstStmt *stmt) {
    lowerer->func = stmt->as.func_decl.id;
    if (!new_block(lowerer, &lowerer->block))
        return false;

    size_t mark = lowerer->binding_count;
    lowerer->scope_depth = 1;
    lowerer->func_mark = mark;

    bool has_self = stmt->as.func_decl.has_self;
    bool ok = true;
    for (size_t i = 0; ok && i < stmt->as.func_decl.param_count + has_self; i++) {
        IrInstr store = {.op = IR_STORE};
        store.a = (IrOperand){.kind = IR_OPERAND_PARAM, .type = current_func(lowerer)->param_types[i]};
        store.a.as.index = (uint32_t)i;

        Token name = has_self && i == 0 ? stmt->as.func_decl.self_name : stmt->as.func_decl.params[i - has_self].name;
        ok = declare_slot(lowerer, name, store.a.type, &store.slot) && emit(lowerer, store) &&
             own(lowerer, store.a.type);
    }

    // mut self arrives as an address, reads and writes of self go through it
    if (ok && has_self && stmt->as.func_decl.self_mutable)
        lowerer->bindings[lowerer->binding_count - stmt->as.func_decl.param_count - 1].is_ref = true;

    if (ok)
        ok = lower_stmt(lowerer, stmt->as.func_decl.body);
    if (ok && !block_terminated(lowerer))
        ok = drop_from(lowerer, mark);
    if (ok)
        ok = finish_func(lowerer);

    lowerer->scope_depth = 0;
    lowerer->binding_count = mark;
    return ok;
}

static bool add_func(IrModule *module, IrFunction func) {
    if (!grow((void **)&module->funcs, &module->func_capacity, module->func_count, sizeof(IrFunction)))
        return false;

    module->funcs[module->func_count++] = func;
    return true;
}

// methods are named Struct.method and take self first, functions from an imported file module.name
static bool declare_func(IrModule *module, const AstProgram *program, const AstStmt *stmt) {
    Token name = stmt->as.func_decl.name;
    IrFunction func = {.name = name, .line = name.line, .column = name.column};
    func.return_type = stmt->as.func_decl.resolved_return;

    func.is_extern = stmt->as.func_decl.is_extern && !stmt->as.func_decl.body;
    func.is_export = stmt->as.func_decl.is_extern && stmt->as.func_decl.body;
    Type owner = stmt->as.func_decl.owner;
    Token module_name = stmt->module > 0 ? program->modules[stmt->module].name : (Token){0};
    if (!stmt->as.func_decl.is_extern && (owner != TYPE_UNKNOWN || stmt->module > 0)) {
        const char *owner_name = owner != TYPE_UNKNOWN ? type_name(owner) : "";
        size_t length = (owner != TYPE_UNKNOWN ? strlen(owner_name) : module_name.length) + 1 + name.length;
        if (!(func.owned_name = malloc(length + 1)))
            return false;
        if (owner != TYPE_UNKNOWN)
            snprintf(func.owned_name, length + 1, "%s.%.*s", owner_name, (int)name.length, name.start);
        else
            snprintf(func.owned_name, length + 1, "%.*s.%.*s", (int)module_name.length, module_name.start,
                     (int)name.length, name.start);
        func.name.start = func.owned_name;
        func.name.length = length;
    }

    bool has_self = stmt->as.func_decl.has_self;
    func.param_count = stmt->as.func_decl.param_count + has_self;
    if (func.param_count > 0 && !(func.param_types = malloc(func.param_count * sizeof(Type)))) {
        free(func.owned_name);
        return false;
    }

    if (has_self)
        func.param_types[0] = stmt->as.func_decl.self_mutable ? type_ptr(owner)
                              : stmt->as.func_decl.self_ref   ? type_ref(owner, false)
                                                              : owner;
    for (size_t i = 0; i < stmt->as.func_decl.param_count; i++)
        func.param_types[i + has_self] = stmt->as.func_decl.params[i].resolved_type;

    if (!add_func(module, func)) {
        free(func.param_types);
        free(func.owned_name);
        return false;
    }

    return true;
}

// top level code that is not a function runs in .init before main
static bool enter_init(Lowerer *lowerer) {
    if (!lowerer->has_init) {
        Token name = {TOKEN_IDENTIFIER, ".init", 5, 0, 0};
        IrFunction init = {.name = name, .is_init = true, .return_type = TYPE_VOID};

        if (!add_func(lowerer->module, init))
            return false;

        lowerer->has_init = true;
        lowerer->init_func = lowerer->module->func_count - 1;
        lowerer->func = lowerer->init_func;
        return new_block(lowerer, &lowerer->block);
    }

    lowerer->func = lowerer->init_func;
    lowerer->block = lowerer->init_block;
    return true;
}

// generic functions and impls only exist as their copies, which sema put at the end
static bool is_template(const AstStmt *stmt) {
    return (stmt->kind == AST_STMT_FUNC_DECL && stmt->as.func_decl.type_param_count > 0) ||
           (stmt->kind == AST_STMT_IMPL && stmt->as.impl.type_param_count > 0);
}

static bool lower_program(Lowerer *lowerer, const AstProgram *program) {
    // same order as the ids sema gave out
    for (size_t i = 0; i < program->count; i++) {
        const AstStmt *stmt = program->stmts[i];
        if (is_template(stmt))
            continue;
        if (stmt->kind == AST_STMT_FUNC_DECL && !declare_func(lowerer->module, program, stmt))
            return false;
        for (size_t m = 0; stmt->kind == AST_STMT_IMPL && m < stmt->as.impl.count; m++) {
            if (!declare_func(lowerer->module, program, stmt->as.impl.methods[m]))
                return false;
        }
    }

    for (size_t i = 0; i < program->count; i++) {
        const AstStmt *stmt = program->stmts[i];
        lowerer->file = stmt->module;

        if (is_template(stmt))
            continue;
        if (stmt->kind == AST_STMT_FUNC_DECL) {
            if (stmt->as.func_decl.body && !lower_func(lowerer, stmt))
                return false;
        } else if (stmt->kind == AST_STMT_IMPL) {
            for (size_t m = 0; m < stmt->as.impl.count; m++) {
                if (!lower_func(lowerer, stmt->as.impl.methods[m]))
                    return false;
            }
        } else if (stmt->kind != AST_STMT_STRUCT_DECL && stmt->kind != AST_STMT_ENUM_DECL &&
                   stmt->kind != AST_STMT_IMPORT) {
            if (!enter_init(lowerer) || !lower_stmt(lowerer, stmt))
                return false;
            lowerer->init_block = lowerer->block;
        }
    }

    if (lowerer->has_init)
        return enter_init(lowerer) && finish_func(lowerer);

    return true;
}

IrModule *ir_lower(const AstProgram *program) {
    IrModule *module = calloc(1, sizeof(IrModule));
    if (!module)
        return NULL;

    Lowerer lowerer = {.module = module};
    bool ok = lower_program(&lowerer, program);
    free(lowerer.bindings);
    free(lowerer.loops);

    if (!ok) {
        ir_module_free(module);
        return NULL;
    }

    return module;
}
