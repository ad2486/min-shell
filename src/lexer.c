#include <ctype.h>
#include <glob.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lexer.h"

struct lexer {
  struct token *tokens;
  int n;
  int max;
  char *buf;
  size_t used;
  size_t size;
  bool in_word;
  bool has_glob;
};

static bool push(struct lexer *lx, struct token tok) {
  if (lx->n == lx->max) {
    fprintf(stderr, "too many tokens\n");
    return false;
  }
  lx->tokens[lx->n++] = tok;
  return true;
}

static bool start_word(struct lexer *lx) {
  if (lx->in_word)
    return true;
  if (!push(lx, CREATE_TOKEN(TOK_WORD, &lx->buf[lx->used])))
    return false;
  lx->in_word = true;
  return true;
}

static bool put(struct lexer *lx, char c) {
  if (!start_word(lx))
    return false;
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

static void close_word(struct lexer *lx) {
  lx->buf[lx->used++] = '\0';
  lx->in_word = false;
}

static bool is_redirect(enum tok_type type) {
  return type == TOK_OUT || type == TOK_APPEND || type == TOK_IN ||
         type == TOK_ERR;
}

static bool expand_glob(struct lexer *lx) {
  char *pattern = lx->tokens[lx->n - 1].text;
  glob_t g;
  if (glob(pattern, GLOB_NOCHECK, NULL, &g) != 0) {
    fprintf(stderr, "%s: glob failed\n", pattern);
    return false;
  }

  bool target = lx->n >= 2 && is_redirect(lx->tokens[lx->n - 2].type);
  if (target && g.gl_pathc > 1) {
    fprintf(stderr, "%s: ambiguous redirect\n", pattern);
    globfree(&g);
    return false;
  }

  lx->n--;
  lx->used = (size_t)(pattern - lx->buf);
  bool ok = true;
  for (size_t i = 0; ok && i < g.gl_pathc; i++) {
    ok = put_str(lx, g.gl_pathv[i]);
    if (ok)
      close_word(lx);
  }
  globfree(&g);
  return ok;
}

static bool end_word(struct lexer *lx) {
  if (!lx->in_word)
    return true;
  close_word(lx);
  if (!lx->has_glob)
    return true;
  lx->has_glob = false;
  return expand_glob(lx);
}

static bool push_op(struct lexer *lx, enum tok_type type) {
  return end_word(lx) && push(lx, CREATE_TOKEN(type, NULL));
}

static bool is_name_char(char c) {
  return isalnum((unsigned char)c) || c == '_';
}

int tokenize(const char *line, int *pos, struct token *tokens, int max,
             char *buf, size_t bufsize, int last_status) {
  struct lexer lx = {.tokens = tokens, .max = max, .buf = buf, .size = bufsize};
  bool ok = true;
  char quote = 0;
  bool stop = false;
  int i;

  for (i = *pos; ok && !stop && line[i] != '\0'; i++) {
    char c = line[i];

    if (quote == '\'' && c != '\'') {
      ok = put(&lx, c);
    } else if (quote != 0 && c == quote) {
      quote = 0;
    } else if (quote == '"' && c == '\\' && line[i + 1] != '\0' &&
               strchr("\"\\$", line[i + 1]) != NULL) {
      ok = put(&lx, line[++i]);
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
    } else if (quote != 0) {
      ok = put(&lx, c);
    } else if (c == '\'' || c == '"') {
      quote = c;
      ok = start_word(&lx);
    } else if (c == '\\' && line[i + 1] != '\0') {
      ok = put(&lx, line[++i]);
    } else if (c == ' ' || c == '\t') {
      ok = end_word(&lx);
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
    } else if (c == '|' && line[i + 1] == '|') {
      ok = push_op(&lx, TOK_OR);
      i++;
      stop = true;
    } else if (c == '|') {
      ok = push_op(&lx, TOK_PIPE);
    } else if (c == '&' && line[i + 1] == '&') {
      ok = push_op(&lx, TOK_AND);
      i++;
      stop = true;
    } else if (c == '&') {
      ok = push_op(&lx, TOK_BG);
      stop = true;
    } else if (c == ';') {
      ok = push_op(&lx, TOK_SEMI);
      stop = true;
    } else {
      if (c == '*' || c == '?' || c == '[')
        lx.has_glob = true;
      ok = put(&lx, c);
    }
  }
  if (ok && quote != 0) {
    fprintf(stderr, "unterminated quote\n");
    ok = false;
  }
  *pos = i;
  if (!ok || !end_word(&lx))
    return -1;
  return lx.n;
}
