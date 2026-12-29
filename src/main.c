#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "builtins.h"
#include "lexer.h"
#include "parser.h"

static int find_in_path(const char *cmd, char *out, size_t size);
static void redirect(const char *path, int flags, int target_fd);

int main(void) {
  int interactive =
      isatty(STDIN_FILENO); // checks if the environment is a terminal
  char *line = NULL;
  size_t cap = 0;
  int last_status = 0;

  while (1) {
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

    struct cmd cmds[MAX_CMDS];
    int ncmds = parse(tokens, n, cmds, MAX_CMDS);
    if (ncmds < 0 || cmds[0].argv[0] == NULL)
      continue;
    if (ncmds > 1) {
      printf("pipeline com %d comandos\n", ncmds);
      continue;
    }

    struct cmd cmd = cmds[0];

    int b = run_builtin(cmd.argv, last_status);
    if (b != -1) {
      last_status = b;
      continue;
    }

    pid_t pid = fork();
    if (pid == 0) {
      char path[PATH_MAX];
      const char *prog = cmd.argv[0];

      if (cmd.in_file)
        redirect(cmd.in_file, O_RDONLY, STDIN_FILENO);
      if (cmd.out_file)
        redirect(cmd.out_file,
                 O_WRONLY | O_CREAT | (cmd.append ? O_APPEND : O_TRUNC),
                 STDOUT_FILENO);
      if (cmd.err_file)
        redirect(cmd.err_file, O_WRONLY | O_CREAT | O_TRUNC, STDERR_FILENO);

      if (strchr(cmd.argv[0], '/') == NULL) {
        if (find_in_path(cmd.argv[0], path, sizeof path) != 0) {
          fprintf(stderr, "%s: command not found\n", cmd.argv[0]);
          _exit(127);
        }
        prog = path;
      }
      execv(prog, cmd.argv);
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

static void redirect(const char *path, int flags, int target_fd) {
  int fd = open(path, flags, 0644);
  if (fd < 0) {
    perror(path);
    _exit(1);
  }
  dup2(fd, target_fd);
  close(fd);
}
