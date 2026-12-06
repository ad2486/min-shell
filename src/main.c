#define MAX_ARGS 64

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void) {
  int interactive = isatty(STDIN_FILENO);
  char *line = NULL;
  size_t cap = 0;
  char *saveptr;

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
  }

  free(line);
}