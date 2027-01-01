#include <stddef.h>
#include <stdio.h>

#include "parser.h"

int parse(struct token *tokens, int quantity, struct cmd *cmds, int max_cmds,
          bool *background) {
  *background = false;
  int ncmds = 0;
  struct cmd *cmd = &cmds[0];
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

    if (type == TOK_PIPE) {
      if (cmd->argv[0] == NULL) {
        fprintf(stderr, "syntax error near '|'\n");
        return -1;
      }
      if (ncmds + 1 == max_cmds) {
        fprintf(stderr, "too many commands\n");
        return -1;
      }
      ncmds++;
      cmd = &cmds[ncmds];
      *cmd = (struct cmd){0};
      argc = 0;
      continue;
    }

    if (type == TOK_BG) {
      if (i != quantity - 1 || cmd->argv[0] == NULL) {
        fprintf(stderr, "syntax error near '&'\n");
        return -1;
      }
      *background = true;
      continue;
    }

    if (type == TOK_ERR_OUT) {
      cmd->err_to_out = true;
      cmd->err_first = cmd->out_file == NULL;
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
    case TOK_ERR_OUT:
    case TOK_PIPE:
    case TOK_BG:
    case TOK_SEMI:
    case TOK_AND:
    case TOK_OR:
      break;
    }
  }
  if (ncmds > 0 && cmd->argv[0] == NULL) {
    fprintf(stderr, "syntax error near '|'\n");
    return -1;
  }
  return ncmds + 1;
}
