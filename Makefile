CC = cc
CFLAGS = -Wall -Wextra -Werror -g -fsanitize=address,undefined -MMD -MP
LDFLAGS = -fsanitize=address,undefined
LDLIBS = -ledit

SRCS = src/main.c src/builtins.c src/lexer.c src/parser.c src/exec.c src/jobs.c src/input.c
OBJS = $(SRCS:.c=.o)

all: min-shell

min-shell: $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

clean:
	rm -f $(OBJS) $(OBJS:.o=.d) min-shell

-include $(OBJS:.o=.d)

.PHONY: all clean
