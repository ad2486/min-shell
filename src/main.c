#include <signal.h>
#include <stdio.h>
#include <unistd.h>

#include "builtins.h"
#include "exec.h"
#include "input.h"
#include "jobs.h"
#include "lexer.h"
#include "parser.h"

#define WORDS_SIZE 8192

static int run_segment(struct token *tokens, int n, const char *text,
                       size_t len, int last_status, bool interactive) {
  struct cmd cmds[MAX_CMDS];
  bool background;
  int ncmds = parse(tokens, n, cmds, MAX_CMDS, &background);
  if (ncmds < 0)
    return -1;
  if (cmds[0].argv[0] == NULL)
    return last_status;

  if (ncmds == 1 && !background) {
    int nassign = count_assignments(cmds[0].argv);
    if (cmds[0].argv[nassign] == NULL) {
      for (int i = 0; i < nassign; i++)
        apply_assignment(cmds[0].argv[i]);
      return 0;
    }
  }

  if (background)
    return run_background(cmds, ncmds, text, len);

  if (ncmds == 1 && is_builtin(cmds[0].argv[0]))
    return run_builtin_cmd(&cmds[0], last_status);

  if (interactive)
    signal(SIGINT, SIG_IGN);
  return run_pipeline(cmds, ncmds, text, len);
}

static const char *op_name(enum tok_type type) {
  return type == TOK_AND ? "&&" : type == TOK_OR ? "||" : ";";
}

static bool run_line(const char *line, int *last_status, bool interactive,
                     bool dry) {
  int pos = 0;
  enum tok_type op = TOK_SEMI;
  while (1) {
    while (line[pos] == ' ' || line[pos] == '\t')
      pos++;
    int start = pos;

    struct token tokens[MAX_ARGS];
    char words[WORDS_SIZE];
    int n = tokenize(line, &pos, tokens, MAX_ARGS, words, sizeof words,
                     *last_status);
    if (n < 0)
      return false;

    enum tok_type next = TOK_SEMI;
    bool has_sep = n > 0 && (tokens[n - 1].type == TOK_SEMI ||
                             tokens[n - 1].type == TOK_AND ||
                             tokens[n - 1].type == TOK_OR);
    if (has_sep)
      next = tokens[--n].type;

    if (n == 0) {
      if (!has_sep && op == TOK_SEMI)
        return true;
      fprintf(stderr, "syntax error near '%s'\n", op_name(has_sep ? next : op));
      return false;
    }

    if (dry) {
      struct cmd cmds[MAX_CMDS];
      bool background;
      if (parse(tokens, n, cmds, MAX_CMDS, &background) < 0)
        return false;
    } else if (op == TOK_SEMI || (op == TOK_AND && *last_status == 0) ||
               (op == TOK_OR && *last_status != 0)) {
      int status = run_segment(tokens, n, line + start, (size_t)(pos - start),
                               *last_status, interactive);
      if (status < 0)
        return false;
      *last_status = status;
      if (status == 128 + SIGINT)
        return false;
    }
    op = next;
  }
}

int main(void) {
  int interactive =
      isatty(STDIN_FILENO); // checks if the environment is a terminal
  int last_status = 0;

  jobs_init(interactive);
  input_init(interactive);
  if (interactive)
    signal(SIGQUIT, SIG_IGN);

  while (1) {
    jobs_reap();

    const char *line = input_read();
    if (line == NULL)
      break;

    if (run_line(line, &last_status, interactive, true))
      run_line(line, &last_status, interactive, false);
  }
  return last_status;
}
