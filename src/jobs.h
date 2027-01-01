#ifndef JOBS_H
#define JOBS_H
#include <stdbool.h>
#include <sys/types.h>

extern bool job_control;

void jobs_init(bool interactive);
int jobs_add(const pid_t *pids, int n, bool background, const char *text,
             size_t len);
int jobs_wait(int idx);
void jobs_reap(void);
void jobs_print(void);
int jobs_fg(char **argv);
int jobs_bg(char **argv);
int jobs_kill(char **argv);
pid_t jobs_last_pid(void);
#endif
