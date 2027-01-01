#ifndef JOBS_H
#define JOBS_H
#include <sys/types.h>

void jobs_add(pid_t pid, const char *text, size_t len);
void jobs_reap(void);
pid_t jobs_last_pid(void);
void jobs_print(void);
#endif
