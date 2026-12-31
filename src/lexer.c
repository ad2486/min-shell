#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "lexer.h"

struct lexer {
  struct token *tokens;
  int n;
  int max;
  char *buf;
  size_t used;
  size_t size;
  bool in_word;
};

static bool push(struct lexer *lx, struct token tok) {
  if (lx->n == lx->max) {
    fprintf(stderr, "too many tokens\n");
    return false;
  }
  lx->tokens[lx->n++] = tok;
  return true;
}

static bool put(struct lexer *lx, char c) {
  if (!lx->in_word) {
    if (!push(lx, CREATE_TOKEN(TOK_WORD, &lx->buf[lx->used])))
      return false;
    lx->in_word = true;
  }
  if (lx->used + 1 >= lx->size) {
    fprintf(stderr, "line too long\n");
    return false;
  }
  lx->buf[lx->used++] = c;
  return true;
}

static bool put_str(struct lexer *lx, const char *s) {
  for (; *s != '\0'; s++)
    if (!put(lx, *s))
      return false;
  return true;
}

static void end_word(struct lexer *lx) {
  if (lx->in_word) {
    lx->buf[lx->used++] = '\0';
    lx->in_word = false;
  }
}

static bool push_op(struct lexer *lx, enum tok_type type) {
  end_word(lx);
  return push(lx, CREATE_TOKEN(type, NULL));
}

static bool is_name_char(char c) {
  return isalnum((unsigned char)c) || c == '_';
}

int tokenize(const char *line, struct token *tokens, int max, char *buf,
             size_t bufsize, int last_status) {
  struct lexer lx = {.tokens = tokens, .max = max, .buf = buf, .size = bufsize};
  bool ok = true;

  for (int i = 0; ok && line[i] != '\0'; i++) {
    char c = line[i];

    if (c == ' ' || c == '\t') {
      end_word(&lx);
    } else if (c == '>' && line[i + 1] == '>') {
      ok = push_op(&lx, TOK_APPEND);
      i++;
    } else if (c == '>') {
      ok = push_op(&lx, TOK_OUT);
    } else if (c == '<') {
      ok = push_op(&lx, TOK_IN);
    } else if (c == '2' && !lx.in_word && line[i + 1] == '>') {
      ok = push_op(&lx, TOK_ERR);
      i++;
    } else if (c == '|') {
      ok = push_op(&lx, TOK_PIPE);
    } else if (c == '&') {
      ok = push_op(&lx, TOK_BG);
    } else if (c == '$' && line[i + 1] == '?') {
      char num[16];
      snprintf(num, sizeof num, "%d", last_status);
      ok = put_str(&lx, num);
      i++;
    } else if (c == '$' && is_name_char(line[i + 1]) &&
               !isdigit((unsigned char)line[i + 1])) {
      char name[256];
      size_t len = 0;
      while (is_name_char(line[i + 1])) {
        if (len < sizeof name - 1)
          name[len++] = line[i + 1];
        i++;
      }
      name[len] = '\0';
      const char *value = getenv(name);
      if (value != NULL)
        ok = put_str(&lx, value);
    } else {
      ok = put(&lx, c);
    }
  }
  if (!ok)
    return -1;
  end_word(&lx);
  return lx.n;
}
