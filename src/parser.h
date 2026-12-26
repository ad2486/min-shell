#ifndef PARSER_H
#define PARSER_H
#include <stdbool.h>

#include "lexer.h"

#define MAX_ARGS 64

struct cmd {
  char *argv[MAX_ARGS];
  char *in_file;
  char *out_file;
  bool append;
  char *err_file;
};

int parse(struct token *tokens, int quantity, struct cmd *cmd);
#endif
