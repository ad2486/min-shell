#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include "jobs.h"
#include "parser.h"

#define MAX_JOBS 32

struct job {
  pid_t pids[MAX_CMDS];
  bool done[MAX_CMDS];
  int npids;
  int alive;
  int status;
  bool stopped;
  bool notify;
  int order;
  bool has_tmodes;
  struct termios tmodes;
  char *text;
};

bool job_control;
static pid_t shell_pgid;
static struct termios shell_tmodes;
static struct job jobs[MAX_JOBS];
static int next_order;
static pid_t last_pid;

pid_t jobs_last_pid(void) { return last_pid; }

static const char *text_of(const struct job *j) {
  return j->text != NULL ? j->text : "";
}

static int to_status(int st) {
  if (WIFEXITED(st))
    return WEXITSTATUS(st);
  if (WIFSIGNALED(st))
    return 128 + WTERMSIG(st);
  if (WIFSTOPPED(st))
    return 128 + WSTOPSIG(st);
  return 1;
}

void jobs_init(bool interactive) {
  if (!interactive)
    return;
  pid_t fg;
  while ((fg = tcgetpgrp(STDIN_FILENO)) >= 0 && fg != getpgrp())
    kill(-getpgrp(), SIGTTIN);

  signal(SIGTSTP, SIG_IGN);
  signal(SIGTTIN, SIG_IGN);
  signal(SIGTTOU, SIG_IGN);

  setpgid(0, 0);
  shell_pgid = getpgrp();
  if (tcsetpgrp(STDIN_FILENO, shell_pgid) < 0) {
    perror("tcsetpgrp");
    return;
  }
  tcgetattr(STDIN_FILENO, &shell_tmodes);
  job_control = true;
}

static void update(pid_t pid, int st) {
  for (int i = 0; i < MAX_JOBS; i++) {
    struct job *j = &jobs[i];
    for (int k = 0; k < j->npids; k++) {
      if (j->pids[k] != pid)
        continue;
      if (WIFSTOPPED(st)) {
        if (!j->stopped) {
          j->stopped = true;
          j->notify = true;
          j->order = ++next_order;
        }
      } else if (WIFCONTINUED(st)) {
        j->stopped = false;
      } else if (!j->done[k]) {
        j->done[k] = true;
        j->alive--;
        if (k == j->npids - 1)
          j->status = to_status(st);
      }
      return;
    }
  }
}

static void remove_job(int idx) {
  free(jobs[idx].text);
  jobs[idx] = (struct job){0};
}

int jobs_add(const pid_t *pids, int n, bool background, const char *text,
             size_t len) {
  if (background)
    last_pid = pids[n - 1];
  for (int i = 0; i < MAX_JOBS; i++) {
    struct job *j = &jobs[i];
    if (j->npids != 0)
      continue;
    *j = (struct job){.npids = n, .alive = n, .order = ++next_order};
    memcpy(j->pids, pids, (size_t)n * sizeof *pids);
    j->text = strndup(text, len);
    if (background)
      fprintf(stderr, "[%d] %d\n", i + 1, (int)last_pid);
    return i;
  }
  fprintf(stderr, "too many jobs\n");
  return -1;
}

int jobs_wait(int idx) {
  struct job *j = &jobs[idx];
  if (job_control)
    tcsetpgrp(STDIN_FILENO, j->pids[0]);

  for (int k = 0; k < j->npids && !j->stopped; k++) {
    while (!j->done[k] && !j->stopped) {
      int st;
      pid_t r = waitpid(j->pids[k], &st, WUNTRACED);
      if (r > 0) {
        update(r, st);
      } else if (errno != EINTR) {
        j->done[k] = true;
        j->alive--;
      }
    }
  }

  if (job_control) {
    if (j->stopped) {
      tcgetattr(STDIN_FILENO, &j->tmodes);
      j->has_tmodes = true;
    }
    tcsetpgrp(STDIN_FILENO, shell_pgid);
    tcsetattr(STDIN_FILENO, TCSADRAIN, &shell_tmodes);
  }

  if (j->stopped) {
    j->notify = false;
    fprintf(stderr, "\n[%d]+ Stopped\t%s\n", idx + 1, text_of(j));
    return 128 + SIGTSTP;
  }
  int status = j->status;
  remove_job(idx);
  if (job_control && (status == 128 + SIGINT || status == 128 + SIGQUIT))
    printf("\n");
  return status;
}

void jobs_reap(void) {
  int st;
  pid_t pid;
  while ((pid = waitpid(-1, &st, WNOHANG | WUNTRACED | WCONTINUED)) > 0)
    update(pid, st);

  for (int i = 0; i < MAX_JOBS; i++) {
    struct job *j = &jobs[i];
    if (j->npids == 0)
      continue;
    if (j->alive == 0) {
      if (j->status == 0)
        fprintf(stderr, "[%d]+ Done\t%s\n", i + 1, text_of(j));
      else if (j->status > 128)
        fprintf(stderr, "[%d]+ Killed (signal %d)\t%s\n", i + 1,
                j->status - 128, text_of(j));
      else
        fprintf(stderr, "[%d]+ Exit %d\t%s\n", i + 1, j->status, text_of(j));
      remove_job(i);
    } else if (j->notify) {
      j->notify = false;
      fprintf(stderr, "[%d]+ Stopped\t%s\n", i + 1, text_of(j));
    }
  }
}

void jobs_print(void) {
  jobs_reap();
  for (int i = 0; i < MAX_JOBS; i++)
    if (jobs[i].npids != 0)
      printf("[%d] %s\t%s\n", i + 1, jobs[i].stopped ? "Stopped" : "Running",
             text_of(&jobs[i]));
}

static int find_job(const char *spec, const char *name) {
  const char *s = spec[0] == '%' ? spec + 1 : spec;
  char *end;
  long n = strtol(s, &end, 10);
  if (*s == '\0' || *end != '\0' || n < 1 || n > MAX_JOBS ||
      jobs[n - 1].npids == 0) {
    fprintf(stderr, "%s: %s: no such job\n", name, spec);
    return -1;
  }
  return (int)n - 1;
}

static int pick(char **argv, const char *name) {
  if (!job_control) {
    fprintf(stderr, "%s: no job control\n", name);
    return -1;
  }
  jobs_reap();
  if (argv[1] == NULL) {
    int best = -1;
    for (int i = 0; i < MAX_JOBS; i++)
      if (jobs[i].npids != 0 && (best < 0 || jobs[i].order > jobs[best].order))
        best = i;
    if (best < 0)
      fprintf(stderr, "%s: no current job\n", name);
    return best;
  }
  return find_job(argv[1], name);
}

int jobs_fg(char **argv) {
  int i = pick(argv, "fg");
  if (i < 0)
    return 1;
  struct job *j = &jobs[i];
  printf("%s\n", text_of(j));
  fflush(stdout);
  tcsetpgrp(STDIN_FILENO, j->pids[0]);
  if (j->has_tmodes)
    tcsetattr(STDIN_FILENO, TCSADRAIN, &j->tmodes);
  j->stopped = false;
  kill(-j->pids[0], SIGCONT);
  return jobs_wait(i);
}

int jobs_bg(char **argv) {
  int i = pick(argv, "bg");
  if (i < 0)
    return 1;
  struct job *j = &jobs[i];
  j->stopped = false;
  kill(-j->pids[0], SIGCONT);
  printf("[%d]+ %s\n", i + 1, text_of(j));
  return 0;
}

static int parse_signal(const char *s) {
  static const struct {
    const char *name;
    int sig;
  } names[] = {{"HUP", SIGHUP},   {"INT", SIGINT},   {"QUIT", SIGQUIT},
               {"KILL", SIGKILL}, {"TERM", SIGTERM}, {"STOP", SIGSTOP},
               {"CONT", SIGCONT}, {"TSTP", SIGTSTP}, {"USR1", SIGUSR1},
               {"USR2", SIGUSR2}};
  if (strncmp(s, "SIG", 3) == 0)
    s += 3;
  char *end;
  long n = strtol(s, &end, 10);
  if (*s != '\0' && *end == '\0')
    return n >= 0 && n < NSIG ? (int)n : -1;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
    if (strcmp(s, names[i].name) == 0)
      return names[i].sig;
  return -1;
}

static int signal_job(struct job *j, int sig) {
  int status = 0;
  if (job_control) {
    if (kill(-j->pids[0], sig) < 0)
      status = 1;
    if (j->stopped && sig != SIGKILL && sig != SIGCONT)
      kill(-j->pids[0], SIGCONT);
  } else {
    for (int k = 0; k < j->npids; k++)
      if (!j->done[k] && kill(j->pids[k], sig) < 0)
        status = 1;
  }
  if (status != 0)
    perror("kill");
  return status;
}

int jobs_kill(char **argv) {
  int sig = SIGTERM;
  int i = 1;
  if (argv[1] != NULL && argv[1][0] == '-' && argv[1][1] != '\0') {
    bool with_s = strcmp(argv[1], "-s") == 0 && argv[2] != NULL;
    const char *name = with_s ? argv[2] : argv[1] + 1;
    sig = parse_signal(name);
    if (sig < 0) {
      fprintf(stderr, "kill: %s: invalid signal\n", name);
      return 1;
    }
    i = with_s ? 3 : 2;
  }
  if (argv[i] == NULL) {
    fprintf(stderr, "usage: kill [-signal] pid | %%job ...\n");
    return 1;
  }

  int status = 0;
  for (; argv[i] != NULL; i++) {
    if (argv[i][0] == '%') {
      int idx = find_job(argv[i], "kill");
      if (idx < 0 || signal_job(&jobs[idx], sig) != 0)
        status = 1;
      continue;
    }
    char *end;
    long pid = strtol(argv[i], &end, 10);
    if (argv[i][0] == '\0' || *end != '\0') {
      fprintf(stderr, "kill: %s: arguments must be process or job IDs\n",
              argv[i]);
      status = 1;
    } else if (kill((pid_t)pid, sig) < 0) {
      perror("kill");
      status = 1;
    }
  }
  return status;
}
