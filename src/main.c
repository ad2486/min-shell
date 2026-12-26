#define MAX_ARGS 64

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "builtins.h"
#include "lexer.h"

static int find_in_path(const char *cmd, char *out, size_t size);

int main(void) {
  int interactive =
      isatty(STDIN_FILENO); // checks if the environment is a terminal
  char *line = NULL;
  size_t cap = 0;
  char *saveptr;
  int last_status = 0;

  while (1) {
    char *argv[MAX_ARGS];
    int argc = 0;

    if (interactive) {
      printf("adsh> ");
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

    struct token tokens[MAX_ARGS];
    int n = tokenize(line, tokens, MAX_ARGS);

    if (n < 0) {
      fprintf(stderr, "too many tokens\n");
      continue;
    }

    const char *names[] = {"WORD", "OUT", "APPEND", "IN", "ERR"};
    for (int i = 0; i < n; i++) {
      printf("[%s %s] ", names[tokens[i].type],
             tokens[i].text ? tokens[i].text : "");
    }
    printf("\n");
    continue;

    char *tok = strtok_r(line, " \t", &saveptr);
    while (tok != NULL && argc < MAX_ARGS - 1) {
      argv[argc++] = tok;
      tok = strtok_r(NULL, " \t", &saveptr);
    }
    argv[argc] = NULL;
    if (argc == 0)
      continue;

    int b = run_builtin(argv, last_status);
    if (b != -1) {
      last_status = b;
      continue;
    }

    pid_t pid = fork();
    if (pid == 0) {
      char path[PATH_MAX];
      const char *prog = argv[0];

      if (strchr(argv[0], '/') == NULL) {
        if (find_in_path(argv[0], path, sizeof path) != 0) {
          fprintf(stderr, "%s: command not found\n", argv[0]);
          _exit(127);
        }
        prog = path;
      }
      execv(prog, argv);
      perror(prog);
      _exit(127);
    } else if (pid < 0) {
      perror("fork");
    } else {
      int status;
      waitpid(pid, &status, 0);
      if (WIFEXITED(status)) {
        last_status = WEXITSTATUS(status);
      } else if (WIFSIGNALED(status)) {
        last_status = 128 + WTERMSIG(status);
      }
    }
  }
  free(line);
  return last_status;
}

static int find_in_path(const char *cmd, char *out, size_t size) {
  char *path_dup;
  char *saveptr;
  char *path = getenv("PATH");
  int status = 1;
  if (path == NULL) {
    return 1;
  }
  path_dup = strdup(path);
  if (path_dup == NULL) {
    return 1;
  }
  for (char *tok = strtok_r(path_dup, ":", &saveptr); tok != NULL;
       tok = strtok_r(NULL, ":", &saveptr)) {
    int n = snprintf(out, size, "%s/%s", tok, cmd);
    if (n > 0 && (size_t)n < size && access(out, X_OK) == 0) {
      status = 0;
      break;
    }
  }
  free(path_dup);
  return status;
}
