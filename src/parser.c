#include <stddef.h>
#include <stdio.h>

#include "parser.h"

int parse(struct token *tokens, int quantity, struct cmd *cmd) {
  *cmd = (struct cmd){0};
  int argc = 0;

  for (int i = 0; i < quantity; i++) {
    enum tok_type type = tokens[i].type;

    if (type == TOK_WORD) {
      if (argc == MAX_ARGS - 1) {
        fprintf(stderr, "too many arguments\n");
        return -1;
      }
      cmd->argv[argc++] = tokens[i].text;
      continue;
    }

    if (i + 1 >= quantity || tokens[i + 1].type != TOK_WORD) {
      static const char *ops[] = {"", ">", ">>", "<", "2>"};
      fprintf(stderr, "syntax error near '%s'\n", ops[type]);
      return -1;
    }
    char *file = tokens[++i].text;

    switch (type) {
    case TOK_OUT:
      cmd->out_file = file;
      break;
    case TOK_APPEND:
      cmd->out_file = file;
      cmd->append = true;
      break;
    case TOK_IN:
      cmd->in_file = file;
      break;
    case TOK_ERR:
      cmd->err_file = file;
      break;
    case TOK_WORD:
      break;
    }
  }
  cmd->argv[argc] = NULL;
  return 0;
}
