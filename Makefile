
CC = clang
CFLAGS = -std=c11 -Wall -Wextra -Werror
INCLUDES = -Iinclude
LLVM_CONFIG = llvm-config
# make LLVM_LINK=--link-static gives a compiler that runs without libLLVM installed.
# --as-needed drops system libs llvm lists but never uses, like z3
LLVM_LINK =
LLVM_CFLAGS = $(shell $(LLVM_CONFIG) --cflags)
STATIC_FLAGS = -Wl,--as-needed
LLVM_LIBS = $(if $(LLVM_LINK),$(STATIC_FLAGS)) \
	$(shell $(LLVM_CONFIG) $(LLVM_LINK) --ldflags --system-libs --libs core target native passes analysis x86 aarch64 riscv) \
	$(if $(LLVM_LINK),-lstdc++)

LEXER_SRC = \
	src/lexer/token.c \
	src/lexer/lexer.c

PARSER_SRC = \
	src/parser/ast.c \
	src/parser/parser.c

SEMA_SRC = \
	src/sema/type.c \
	src/sema/sema.c

IR_SRC = \
	src/ir/ir.c \
	src/ir/lower.c

SRC = \
	src/main.c \
	$(LEXER_SRC) \
	$(PARSER_SRC) \
	$(SEMA_SRC) \
	$(IR_SRC) \
	$(CODEGEN_SRC)

CODEGEN_SRC = \
	src/codegen/codegen.c

RUNTIME_INC = build/runtime.inc
CORE_INC = build/core.inc

TARGET = build/nili
# the compiler written in nili, built by the c one
STAGE1 = build/nili-stage1
STAGE1_SRC = $(shell find src -name '*.nili')
TEST_LEXER = build/test_lexer
TEST_PARSER = build/test_parser
TEST_SEMA = build/test_sema
TEST_IR = build/test_ir

all: $(TARGET)

$(TARGET): $(SRC) $(RUNTIME_INC) $(CORE_INC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) -Ibuild $(LLVM_CFLAGS) $(SRC) $(LLVM_LIBS) -o $(TARGET)

# the runtime source is baked into the compiler as one c string
$(RUNTIME_INC): runtime/runtime.c
	mkdir -p build
	awk '{ gsub(/\\/, "\\\\"); gsub(/"/, "\\\""); print "\"" $$0 "\\n\"" }' runtime/runtime.c > $(RUNTIME_INC)

$(CORE_INC): runtime/core.nili
	mkdir -p build
	awk '{ gsub(/\\/, "\\\\"); gsub(/"/, "\\\""); print "\"" $$0 "\\n\"" }' runtime/core.nili > $(CORE_INC)

$(STAGE1): $(TARGET) $(STAGE1_SRC)
	./$(TARGET) build src/main.nili -o $(STAGE1)

test: $(TARGET) $(STAGE1) $(TEST_LEXER) $(TEST_PARSER) $(TEST_SEMA) $(TEST_IR)
	./$(TEST_LEXER)
	./$(TEST_PARSER)
	./$(TEST_SEMA)
	./$(TEST_IR)
	sh tests/run.sh $(TARGET)
	sh tests/stage1.sh $(TARGET) $(STAGE1)
	sh tests/freestanding.sh $(TARGET)

$(TEST_LEXER): tests/lexer/test_lexer.c $(LEXER_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/lexer/test_lexer.c $(LEXER_SRC) -o $(TEST_LEXER)

$(TEST_PARSER): tests/parser/test_parser.c $(LEXER_SRC) $(PARSER_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/parser/test_parser.c $(LEXER_SRC) $(PARSER_SRC) -o $(TEST_PARSER)

$(TEST_SEMA): tests/sema/test_sema.c $(LEXER_SRC) $(PARSER_SRC) $(SEMA_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/sema/test_sema.c $(LEXER_SRC) $(PARSER_SRC) $(SEMA_SRC) -o $(TEST_SEMA)

$(TEST_IR): tests/ir/test_ir.c $(LEXER_SRC) $(PARSER_SRC) $(SEMA_SRC) $(IR_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/ir/test_ir.c $(LEXER_SRC) $(PARSER_SRC) $(SEMA_SRC) $(IR_SRC) -o $(TEST_IR)

clean:
	rm -f $(TARGET) $(STAGE1) $(RUNTIME_INC) $(TEST_LEXER) $(TEST_PARSER) $(TEST_SEMA) $(TEST_IR)

.PHONY: all test clean
