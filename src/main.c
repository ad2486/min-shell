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

int main(void) {
  int interactive =
      isatty(STDIN_FILENO); // checks if the environment is a terminal
  int last_status = 0;

  input_init(interactive);
  if (interactive)
    signal(SIGQUIT, SIG_IGN);

  while (1) {
    jobs_reap();

    const char *line = input_read();
    if (line == NULL)
      break;

    struct token tokens[MAX_ARGS];
    char words[WORDS_SIZE];
    int n = tokenize(line, tokens, MAX_ARGS, words, sizeof words, last_status);
    if (n < 0)
      continue;

    struct cmd cmds[MAX_CMDS];
    bool background;
    int ncmds = parse(tokens, n, cmds, MAX_CMDS, &background);
    if (ncmds < 0 || cmds[0].argv[0] == NULL)
      continue;

    if (background) {
      pid_t pid = run_background(cmds, ncmds);
      if (pid > 0)
        jobs_add(pid, line);
      last_status = 0;
      continue;
    }

    if (ncmds == 1) {
      int b = run_builtin(cmds[0].argv, last_status);
      if (b != -1) {
        last_status = b;
        continue;
      }
    }

    if (interactive)
      signal(SIGINT, SIG_IGN);
    last_status = run_pipeline(cmds, ncmds);
    if (interactive &&
        (last_status == 128 + SIGINT || last_status == 128 + SIGQUIT))
      printf("\n");
  }
  return last_status;
}
