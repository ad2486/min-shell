#ifndef EXEC_H
#define EXEC_H
#include "parser.h"

int run_command(struct cmd *cmd);
int run_pipeline(struct cmd *cmds, int ncmds);
#endif
