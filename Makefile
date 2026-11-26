
CC = clang
CFLAGS = -std=c11 -Wall -Wextra -Werror
INCLUDES = -Iinclude

LEXER_SRC = \
	src/lexer/token.c \
	src/lexer/lexer.c

PARSER_SRC = \
	src/parser/ast.c \
	src/parser/parser.c

SRC = \
	src/main.c \
	$(LEXER_SRC) \
	$(PARSER_SRC)

TARGET = build/nili
TEST_LEXER = build/test_lexer
TEST_PARSER = build/test_parser

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) $(SRC) -o $(TARGET)

test: $(TEST_LEXER) $(TEST_PARSER)
	./$(TEST_LEXER)
	./$(TEST_PARSER)

$(TEST_LEXER): tests/lexer/test_lexer.c $(LEXER_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/lexer/test_lexer.c $(LEXER_SRC) -o $(TEST_LEXER)

$(TEST_PARSER): tests/parser/test_parser.c $(LEXER_SRC) $(PARSER_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/parser/test_parser.c $(LEXER_SRC) $(PARSER_SRC) -o $(TEST_PARSER)

clean:
	rm -f $(TARGET) $(TEST_LEXER) $(TEST_PARSER)

.PHONY: all test clean
