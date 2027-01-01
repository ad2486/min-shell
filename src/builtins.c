#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "builtins.h"
#include "jobs.h"

struct builtin {
  const char *name;
  int (*fn)(char **argv, int last_status);
};

static int builtin_pwd(char **argv, int last_status) {
  (void)argv;
  (void)last_status;
  char cwd[PATH_MAX];
  if (getcwd(cwd, sizeof cwd) == NULL) {
    perror("pwd");
    return 1;
  }
  printf("%s\n", cwd);
  return 0;
}

static int builtin_exit(char **argv, int last_status) {
  if (argv[1] == NULL) {
    exit(last_status);
  }

  char *end;
  long n = strtol(argv[1], &end, 10);
  if (*end != '\0') {
    fprintf(stderr, "exit: %s: numeric argument expected\n", argv[1]);
    return 1;
  }
  exit((int)n);
}

static int builtin_cd(char **argv, int last_status) {
  (void)last_status;
  const char *target;
  if (argv[1] == NULL)
    target = getenv("HOME");
  else if (strcmp(argv[1], "-") == 0)
    target = getenv("OLDPWD");
  else
    target = argv[1];

  if (target == NULL) {
    fprintf(stderr, "cd: HOME/OLDPWD not set\n");
    return 1;
  }

  char old[PATH_MAX];
  if (getcwd(old, sizeof old) == NULL) {
    perror("cd");
    return 1;
  }
  if (chdir(target) == -1) {
    perror("cd");
    return 1;
  }
  setenv("OLDPWD", old, 1);
  char new[PATH_MAX];
  getcwd(new, sizeof new);
  setenv("PWD", new, 1);
  return 0;
}

static int builtin_jobs(char **argv, int last_status) {
  (void)argv;
  (void)last_status;
  jobs_print();
  return 0;
}

static int builtin_fg(char **argv, int last_status) {
  (void)last_status;
  return jobs_fg(argv);
}

static int builtin_bg(char **argv, int last_status) {
  (void)last_status;
  return jobs_bg(argv);
}

static const struct builtin builtins[] = {
    {"pwd", builtin_pwd},   {"exit", builtin_exit}, {"cd", builtin_cd},
    {"jobs", builtin_jobs}, {"fg", builtin_fg},     {"bg", builtin_bg}};

bool is_builtin(const char *name) {
  for (size_t i = 0; i < sizeof builtins / sizeof builtins[0]; i++)
    if (strcmp(name, builtins[i].name) == 0)
      return true;
  return false;
}

int run_builtin(char **argv, int last_status) {
  for (size_t i = 0; i < sizeof builtins / sizeof builtins[0]; i++) {
    if (strcmp(argv[0], builtins[i].name) == 0) {
      return builtins[i].fn(argv, last_status);
    }
  }
  return -1;
}