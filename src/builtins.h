#ifndef BUILTINS_H
#define BUILTINS_H
#include <stdbool.h>

bool is_builtin(const char *name);
int count_assignments(char **argv);
void apply_assignment(const char *word);
int run_builtin(char **argv, int last_status);
#endif
