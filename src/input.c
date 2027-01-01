#include <histedit.h>
#include <limits.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#include "input.h"

#define PROMPT "adsh> "
#define HISTORY_SIZE 1000

static bool use_editline;
static pid_t owner;
static EditLine *el;
static History *hist;
static char history_path[PATH_MAX];

static char *line;
static size_t cap;

static sigjmp_buf jump;
static volatile sig_atomic_t can_jump;

static char *prompt(EditLine *e) {
  (void)e;
  return PROMPT;
}

static void on_sigint(int sig) {
  (void)sig;
  if (can_jump)
    siglongjmp(jump, 1);
}

static void input_end(void) {
  if (getpid() != owner)
    return;
  HistEvent ev;
  if (history_path[0] != '\0')
    history(hist, &ev, H_SAVE, history_path);
  history_end(hist);
  el_end(el);
}

void input_init(bool interactive) {
  if (!interactive)
    return;
  el = el_init("adsh", stdin, stdout, stderr);
  if (el == NULL)
    return;
  use_editline = true;
  el_set(el, EL_PROMPT, prompt);
  el_set(el, EL_EDITOR, "emacs");

  HistEvent ev;
  hist = history_init();
  history(hist, &ev, H_SETSIZE, HISTORY_SIZE);
  history(hist, &ev, H_SETUNIQUE, 1);
  el_set(el, EL_HIST, history, hist);

  const char *home = getenv("HOME");
  if (home != NULL) {
    int n =
        snprintf(history_path, sizeof history_path, "%s/.adsh_history", home);
    if (n < 0 || (size_t)n >= sizeof history_path)
      history_path[0] = '\0';
    else
      history(hist, &ev, H_LOAD, history_path);
  }
  owner = getpid();
  atexit(input_end);
}

static const char *store(const char *s, size_t len) {
  if (len + 1 > cap) {
    char *grown = realloc(line, len + 1);
    if (grown == NULL) {
      perror("realloc");
      return "";
    }
    line = grown;
    cap = len + 1;
  }
  memcpy(line, s, len);
  line[len] = '\0';
  return line;
}

static const char *read_plain(void) {
  ssize_t n = getline(&line, &cap, stdin);
  if (n == -1)
    return NULL;
  if (n > 0 && line[n - 1] == '\n')
    line[n - 1] = '\0';
  return line;
}

const char *input_read(void) {
  if (!use_editline)
    return read_plain();

  struct sigaction sa = {0};
  sa.sa_handler = on_sigint;
  sa.sa_flags = SA_RESTART;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGINT, &sa, NULL);

  if (sigsetjmp(jump, 1)) {
    can_jump = 0;
    el_reset(el);
    printf("\n");
    return "";
  }
  can_jump = 1;
  int count;
  const char *s = el_gets(el, &count);
  can_jump = 0;

  if (s == NULL || count <= 0) {
    printf("\n");
    return NULL;
  }
  size_t len = (size_t)count;
  if (s[len - 1] == '\n')
    len--;
  const char *result = store(s, len);
  if (result[0] != '\0') {
    HistEvent ev;
    history(hist, &ev, H_ENTER, result);
  }
  return result;
}
