#include <unistd.h>
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "builtins.h"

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

static const struct builtin builtins[] = {
    {"pwd", builtin_pwd},
    {"exit", builtin_exit}
};

int run_builtin(char **argv, int last_status) {
    for (size_t i = 0; i < sizeof builtins / sizeof builtins[0]; i++) {
        if (strcmp(argv[0], builtins[i].name) == 0) {
            return builtins[i].fn(argv, last_status);
        }
    }
    return -1;
}