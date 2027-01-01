#ifndef PARSER_H
#define PARSER_H
#include <stdbool.h>

#include "lexer.h"

#define MAX_ARGS 64
#define MAX_CMDS 16

struct cmd {
  char *argv[MAX_ARGS];
  char *in_file;
  char *out_file;
  bool append;
  char *err_file;
  bool err_to_out;
  bool err_first;
};

int parse(struct token *tokens, int quantity, struct cmd *cmds, int max_cmds,
          bool *background);
#endif
