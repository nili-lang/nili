
CC = clang
CFLAGS = -std=c11 -Wall -Wextra -Werror
INCLUDES = -Iinclude
LLVM_CFLAGS = $(shell llvm-config --cflags)
LLVM_LIBS = $(shell llvm-config --ldflags --system-libs --libs core target native passes analysis)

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

TARGET = build/nili
TEST_LEXER = build/test_lexer
TEST_PARSER = build/test_parser
TEST_SEMA = build/test_sema
TEST_IR = build/test_ir

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) $(LLVM_CFLAGS) $(SRC) $(LLVM_LIBS) -o $(TARGET)

test: $(TARGET) $(TEST_LEXER) $(TEST_PARSER) $(TEST_SEMA) $(TEST_IR)
	./$(TEST_LEXER)
	./$(TEST_PARSER)
	./$(TEST_SEMA)
	./$(TEST_IR)
	sh tests/run.sh $(TARGET)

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
	rm -f $(TARGET) $(TEST_LEXER) $(TEST_PARSER) $(TEST_SEMA) $(TEST_IR)

.PHONY: all test clean
