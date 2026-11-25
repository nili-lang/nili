
CC = clang
CFLAGS = -std=c11 -Wall -Wextra -Werror
INCLUDES = -Iinclude

LEXER_SRC = \
	src/lexer/token.c \
	src/lexer/lexer.c

SRC = \
	src/main.c \
	$(LEXER_SRC)

TARGET = build/nili
TEST_LEXER = build/test_lexer

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) $(SRC) -o $(TARGET)

test: $(TEST_LEXER)
	./$(TEST_LEXER)

$(TEST_LEXER): tests/lexer/test_lexer.c $(LEXER_SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) tests/lexer/test_lexer.c $(LEXER_SRC) -o $(TEST_LEXER)

clean:
	rm -f $(TARGET) $(TEST_LEXER)

.PHONY: all test clean
