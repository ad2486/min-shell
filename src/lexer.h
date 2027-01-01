#ifndef LEXER_H
#define LEXER_H

enum tok_type {
  TOK_WORD,
  TOK_OUT,
  TOK_APPEND,
  TOK_IN,
  TOK_ERR,
  TOK_ERR_OUT,
  TOK_PIPE,
  TOK_BG,
  TOK_SEMI,
  TOK_AND,
  TOK_OR,
};

struct token {
  enum tok_type type;
  char *text;
};

#define CREATE_TOKEN(token_type, token_text)                                   \
  (struct token) { .type = token_type, .text = token_text }

#include <stddef.h>

int tokenize(const char *line, int *pos, struct token *tokens, int max,
             char *buf, size_t bufsize, int last_status);
#endif
