#define MAX_ARGS 64

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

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
    char *tok = strtok_r(line, " \t", &saveptr);
    while (tok != NULL && argc < MAX_ARGS - 1) {
      argv[argc++] = tok;
      tok = strtok_r(NULL, " \t", &saveptr);
    }
    argv[argc] = NULL;
    if (argc == 0)
      continue;

    if (strcmp(argv[0], "exit") == 0)
      break;

    pid_t pid = fork();
    if (pid == 0) {
      execvp(argv[0], argv);
      perror(argv[0]);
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