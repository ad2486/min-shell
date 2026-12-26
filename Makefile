CC = cc
CFLAGS = -Wall -Wextra -Werror -g -fsanitize=address,undefined
LDFLAGS = -fsanitize=address,undefined

SRCS = src/main.c src/builtins.c src/lexer.c
OBJS = $(SRCS:.c=.o)

all: min-shell

min-shell: $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

clean:
	rm -f $(OBJS) min-shell

.PHONY: all clean
