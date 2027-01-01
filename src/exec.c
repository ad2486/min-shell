#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "builtins.h"
#include "exec.h"
#include "jobs.h"

static int find_in_path(const char *cmd, char *out, size_t size) {
  char *path_dup;
  char *saveptr;
  char *path = getenv("PATH");
  int status = 1;
  if (path == NULL) {
    return 1;
  }
  path_dup = strdup(path);
  if (path_dup == NULL) {
    return 1;
  }
  for (char *tok = strtok_r(path_dup, ":", &saveptr); tok != NULL;
       tok = strtok_r(NULL, ":", &saveptr)) {
    int n = snprintf(out, size, "%s/%s", tok, cmd);
    if (n > 0 && (size_t)n < size && access(out, X_OK) == 0) {
      status = 0;
      break;
    }
  }
  free(path_dup);
  return status;
}

static bool redirect(const char *path, int flags, int target_fd) {
  int fd = open(path, flags, 0644);
  if (fd < 0) {
    perror(path);
    return false;
  }
  dup2(fd, target_fd);
  close(fd);
  return true;
}

static bool apply_redirects(struct cmd *cmd) {
  if (cmd->err_to_out && cmd->err_first)
    dup2(STDOUT_FILENO, STDERR_FILENO);
  if (cmd->in_file && !redirect(cmd->in_file, O_RDONLY, STDIN_FILENO))
    return false;
  if (cmd->out_file &&
      !redirect(cmd->out_file,
                O_WRONLY | O_CREAT | (cmd->append ? O_APPEND : O_TRUNC),
                STDOUT_FILENO))
    return false;
  if (cmd->err_file &&
      !redirect(cmd->err_file, O_WRONLY | O_CREAT | O_TRUNC, STDERR_FILENO))
    return false;
  if (cmd->err_to_out && !cmd->err_first)
    dup2(STDOUT_FILENO, STDERR_FILENO);
  return true;
}

int run_builtin_cmd(struct cmd *cmd, int last_status) {
  int saved[3];
  fflush(NULL);
  for (int fd = 0; fd < 3; fd++)
    saved[fd] = fcntl(fd, F_DUPFD_CLOEXEC, 10);

  int status = apply_redirects(cmd) ? run_builtin(cmd->argv, last_status) : 1;

  fflush(NULL);
  for (int fd = 0; fd < 3; fd++) {
    if (saved[fd] >= 0) {
      dup2(saved[fd], fd);
      close(saved[fd]);
    }
  }
  return status;
}

static void exec_child(struct cmd *cmd, bool background) {
  char path[PATH_MAX];

  void (*disposition)(int) = background && !job_control ? SIG_IGN : SIG_DFL;
  signal(SIGINT, disposition);
  signal(SIGQUIT, disposition);
  signal(SIGTSTP, SIG_DFL);
  signal(SIGTTIN, SIG_DFL);
  signal(SIGTTOU, SIG_DFL);

  if (!apply_redirects(cmd))
    _exit(1);

  int nassign = count_assignments(cmd->argv);
  for (int i = 0; i < nassign; i++)
    apply_assignment(cmd->argv[i]);
  char **argv = cmd->argv + nassign;
  if (argv[0] == NULL)
    _exit(0);

  if (is_builtin(argv[0])) {
    job_control = false;
    int status = run_builtin(argv, 0);
    fflush(NULL);
    _exit(status);
  }

  const char *prog = argv[0];
  if (strchr(argv[0], '/') == NULL) {
    if (find_in_path(argv[0], path, sizeof path) != 0) {
      fprintf(stderr, "%s: command not found\n", argv[0]);
      _exit(127);
    }
    prog = path;
  }
  execv(prog, argv);
  perror(prog);
  _exit(127);
}

static int wait_status(pid_t pid) {
  int status;
  if (waitpid(pid, &status, 0) < 0) {
    perror("waitpid");
    return 1;
  }
  if (WIFEXITED(status))
    return WEXITSTATUS(status);
  if (WIFSIGNALED(status))
    return 128 + WTERMSIG(status);
  return 1;
}

static int spawn(struct cmd *cmds, int ncmds, bool background, pid_t *pids) {
  int started = 0;
  int prev_read = -1;
  fflush(NULL);

  for (int i = 0; i < ncmds; i++) {
    bool last = (i == ncmds - 1);
    int fds[2];

    if (!last && pipe(fds) < 0) {
      perror("pipe");
      break;
    }

    pid_t pid = fork();
    if (pid < 0) {
      perror("fork");
      if (!last) {
        close(fds[0]);
        close(fds[1]);
      }
      break;
    }

    if (job_control)
      setpgid(pid == 0 ? 0 : pid, started == 0 ? 0 : pids[0]);

    if (pid == 0) {
      if (job_control && !background)
        tcsetpgrp(STDIN_FILENO, getpgrp());
      if (prev_read != -1) {
        dup2(prev_read, STDIN_FILENO);
        close(prev_read);
      } else if (background && !job_control) {
        redirect("/dev/null", O_RDONLY, STDIN_FILENO);
      }
      if (!last) {
        dup2(fds[1], STDOUT_FILENO);
        close(fds[0]);
        close(fds[1]);
      }
      exec_child(&cmds[i], background);
    }

    pids[started++] = pid;
    if (prev_read != -1)
      close(prev_read);
    if (last) {
      prev_read = -1;
    } else {
      close(fds[1]);
      prev_read = fds[0];
    }
  }

  if (prev_read != -1)
    close(prev_read);
  return started;
}

int run_pipeline(struct cmd *cmds, int ncmds, const char *text, size_t len) {
  pid_t pids[MAX_CMDS];
  int started = spawn(cmds, ncmds, false, pids);
  if (started == 0)
    return 1;

  int idx = jobs_add(pids, started, false, text, len);
  int status = 1;
  if (idx >= 0) {
    status = jobs_wait(idx);
  } else {
    for (int i = 0; i < started; i++)
      status = wait_status(pids[i]);
  }
  return started == ncmds ? status : 1;
}

int run_background(struct cmd *cmds, int ncmds, const char *text, size_t len) {
  pid_t pids[MAX_CMDS];
  int started = spawn(cmds, ncmds, true, pids);
  if (started > 0)
    jobs_add(pids, started, true, text, len);
  return started == ncmds ? 0 : 1;
}
