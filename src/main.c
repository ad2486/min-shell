#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "builtins.h"
#include "exec.h"
#include "lexer.h"
#include "parser.h"

int main(void) {
  int interactive =
      isatty(STDIN_FILENO); // checks if the environment is a terminal
  char *line = NULL;
  size_t cap = 0;
  int last_status = 0;

  while (1) {
    if (interactive) {
      printf("adsh> ");
      fflush(stdout);
    }

    ssize_t numchar = getline(&line, &cap, stdin);
    if (numchar == -1) {
      if (interactive)
        printf("\n");
      break;
    }

    if (numchar > 0 && line[numchar - 1] == '\n') {
      line[numchar - 1] = '\0';
    }

    struct token tokens[MAX_ARGS];
    int n = tokenize(line, tokens, MAX_ARGS);

    if (n < 0) {
      fprintf(stderr, "too many tokens\n");
      continue;
    }

    struct cmd cmds[MAX_CMDS];
    int ncmds = parse(tokens, n, cmds, MAX_CMDS);
    if (ncmds < 0 || cmds[0].argv[0] == NULL)
      continue;
    if (ncmds > 1) {
      printf("pipeline com %d comandos\n", ncmds);
      continue;
    }

    struct cmd cmd = cmds[0];

    int b = run_builtin(cmd.argv, last_status);
    if (b != -1) {
      last_status = b;
      continue;
    }
    last_status = run_command(&cmd);
  }
  free(line);
  return last_status;
}
