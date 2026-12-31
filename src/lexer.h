#ifndef LEXER_H
#define LEXER_H

enum tok_type {
  TOK_WORD,
  TOK_OUT,
  TOK_APPEND,
  TOK_IN,
  TOK_ERR,
  TOK_PIPE,
  TOK_BG,
};

struct token {
  enum tok_type type;
  char *text;
};

#define CREATE_TOKEN(token_type, token_text)                                   \
  (struct token) { .type = token_type, .text = token_text }

int tokenize(char *line, struct token *tokens, int max);
#endif
