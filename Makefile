
CC = clang
CFLAGS = -std=c11 -Wall -Wextra -Werror
INCLUDES = -Iinclude

LEXER_SRC = \
	src/lexer/token.c \
	src/lexer/lexer.c

PARSER_SRC = \
	src/parser/ast.c \
	src/parser/parser.c

SEMA_SRC = \
	src/sema/sema.c

SRC = \
	src/main.c \
	$(LEXER_SRC) \
	$(PARSER_SRC) \
	$(SEMA_SRC)

TARGET = build/nili
TEST_LEXER = build/test_lexer
TEST_PARSER = build/test_parser
TEST_SEMA = build/test_sema

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) $(SRC) -o $(TARGET)

test: $(TEST_LEXER) $(TEST_PARSER) $(TEST_SEMA)
	./$(TEST_LEXER)
	./$(TEST_PARSER)
	./$(TEST_SEMA)

$(TEST_LEXER): tests/lexer/test_lexer.c $(LEXER_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/lexer/test_lexer.c $(LEXER_SRC) -o $(TEST_LEXER)

$(TEST_PARSER): tests/parser/test_parser.c $(LEXER_SRC) $(PARSER_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/parser/test_parser.c $(LEXER_SRC) $(PARSER_SRC) -o $(TEST_PARSER)

$(TEST_SEMA): tests/sema/test_sema.c $(LEXER_SRC) $(PARSER_SRC) $(SEMA_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/sema/test_sema.c $(LEXER_SRC) $(PARSER_SRC) $(SEMA_SRC) -o $(TEST_SEMA)

clean:
	rm -f $(TARGET) $(TEST_LEXER) $(TEST_PARSER) $(TEST_SEMA)

.PHONY: all test clean
