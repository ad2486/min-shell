#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "builtins.h"
#include "exec.h"
#include "jobs.h"
#include "lexer.h"
#include "parser.h"

#define PROMPT "adsh> "

static void on_sigint(int sig) {
  (void)sig;
  ssize_t r = write(STDOUT_FILENO, "\n" PROMPT, sizeof("\n" PROMPT) - 1);
  (void)r;
}

static void set_sigint(void (*handler)(int)) {
  struct sigaction sa = {0};
  sa.sa_handler = handler;
  sa.sa_flags = SA_RESTART;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGINT, &sa, NULL);
}

int main(void) {
  int interactive =
      isatty(STDIN_FILENO); // checks if the environment is a terminal
  char *line = NULL;
  char *text = NULL;
  size_t cap = 0;
  int last_status = 0;

  if (interactive) {
    set_sigint(on_sigint);
    signal(SIGQUIT, SIG_IGN);
  }

  while (1) {
    jobs_reap();
    if (interactive) {
      printf(PROMPT);
      fflush(stdout);
    }

    ssize_t numchar = getline(&line, &cap, stdin);
    if (numchar == -1) {
      if (interactive)
        printf("\n");
      break;
    }

    if (numchar > 0 && line[numchar - 1] == '\n') {
      line[numchar - 1] = '\0';
    }

    free(text);
    text = strdup(line);
    if (text == NULL) {
      perror("strdup");
      continue;
    }

    struct token tokens[MAX_ARGS];
    int n = tokenize(line, tokens, MAX_ARGS);

    if (n < 0) {
      fprintf(stderr, "too many tokens\n");
      continue;
    }

    struct cmd cmds[MAX_CMDS];
    bool background;
    int ncmds = parse(tokens, n, cmds, MAX_CMDS, &background);
    if (ncmds < 0 || cmds[0].argv[0] == NULL)
      continue;

    if (background) {
      pid_t pid = run_background(cmds, ncmds);
      if (pid > 0)
        jobs_add(pid, text);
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
      set_sigint(SIG_IGN);
    last_status = run_pipeline(cmds, ncmds);
    if (interactive) {
      set_sigint(on_sigint);
      if (last_status == 128 + SIGINT || last_status == 128 + SIGQUIT)
        printf("\n");
    }
  }
  free(line);
  free(text);
  return last_status;
}
