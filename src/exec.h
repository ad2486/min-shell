#ifndef EXEC_H
#define EXEC_H
#include <sys/types.h>

#include "parser.h"

int run_builtin_cmd(struct cmd *cmd, int last_status);
int run_pipeline(struct cmd *cmds, int ncmds);
pid_t run_background(struct cmd *cmds, int ncmds);
#endif
