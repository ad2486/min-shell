#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

#include "jobs.h"

#define MAX_JOBS 32

struct job {
  pid_t pid;
  char *text;
};

static struct job jobs[MAX_JOBS];
static pid_t last_pid;

pid_t jobs_last_pid(void) { return last_pid; }

void jobs_add(pid_t pid, const char *text, size_t len) {
  last_pid = pid;
  for (int i = 0; i < MAX_JOBS; i++) {
    if (jobs[i].pid == 0) {
      jobs[i].pid = pid;
      jobs[i].text = strndup(text, len);
      fprintf(stderr, "[%d] %d\n", i + 1, (int)pid);
      return;
    }
  }
  fprintf(stderr, "too many jobs, not tracking %d\n", (int)pid);
}

void jobs_reap(void) {
  int status;
  pid_t pid;
  while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
    for (int i = 0; i < MAX_JOBS; i++) {
      if (jobs[i].pid != pid)
        continue;
      const char *text = jobs[i].text ? jobs[i].text : "";
      if (WIFEXITED(status) && WEXITSTATUS(status) != 0)
        fprintf(stderr, "[%d]+ Exit %d\t%s\n", i + 1, WEXITSTATUS(status),
                text);
      else if (WIFSIGNALED(status))
        fprintf(stderr, "[%d]+ Killed (signal %d)\t%s\n", i + 1,
                WTERMSIG(status), text);
      else
        fprintf(stderr, "[%d]+ Done\t%s\n", i + 1, text);
      free(jobs[i].text);
      jobs[i] = (struct job){0};
      break;
    }
  }
}

void jobs_print(void) {
  jobs_reap();
  for (int i = 0; i < MAX_JOBS; i++)
    if (jobs[i].pid != 0)
      printf("[%d] Running\t%s\n", i + 1, jobs[i].text ? jobs[i].text : "");
}
