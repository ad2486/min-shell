#include <stdbool.h>
#include <stddef.h>

#include "lexer.h"

int tokenize(char *line, struct token *tokens, int max) {
  int n = 0;
  bool in_word = false;

  for (int i = 0; line[i] != '\0'; i++) {
    if (n == max)
      return -1;

    char c = line[i];

    if (c == ' ' || c == '\t') {
      line[i] = '\0';
      in_word = false;
    } else if (c == '>') {
      line[i] = '\0';
      in_word = false;
      if (line[i + 1] == '>') {
        line[i + 1] = '\0';
        i++;
        tokens[n++] = CREATE_TOKEN(TOK_APPEND, NULL);
      } else {
        tokens[n++] = CREATE_TOKEN(TOK_OUT, NULL);
      }
    } else if (c == '<') {
      line[i] = '\0';
      in_word = false;
      tokens[n++] = CREATE_TOKEN(TOK_IN, NULL);
    } else if (c == '2' && !in_word && line[i + 1] == '>') {
      line[i] = '\0';
      line[i + 1] = '\0';
      i++;
      tokens[n++] = CREATE_TOKEN(TOK_ERR, NULL);
    } else if (c == '|') {
      line[i] = '\0';
      in_word = false;
      tokens[n++] = CREATE_TOKEN(TOK_PIPE, NULL);
    } else if (c == '&') {
      line[i] = '\0';
      in_word = false;
      tokens[n++] = CREATE_TOKEN(TOK_BG, NULL);
    } else if (!in_word) {
      tokens[n++] = CREATE_TOKEN(TOK_WORD, &line[i]);
      in_word = true;
    }
  }
  return n;
}
