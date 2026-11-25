
CC = clang
CFLAGS = -std=c11 -Wall -Wextra -Werror
INCLUDES = -Iinclude

SRC = \
	src/main.c \
	src/lexer/token.c \
	src/lexer/lexer.c

TARGET = build/nili

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) $(SRC) -o $(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all clean
