# min-shell

A minimal Unix shell written in C, built to learn how a shell works under the hood: processes, file descriptors, pipes, signals and job control. The step-by-step roadmap (in Portuguese) is in [INSTRUCTIONS.md](INSTRUCTIONS.md).

```
adsh> ls src/*.c | wc -l
       7
adsh> make > /dev/null 2>&1 && echo built || echo failed
built
adsh> sleep 30
^Z
[1]+ Stopped	sleep 30
adsh> bg
[1]+ sleep 30
```

## Building and running

Requirements: a C compiler (`cc`), `make` and `libedit`.

- **macOS:** `libedit` ships with the system.
- **Linux:** install your distribution's `libedit` package (`libedit-dev` on Debian/Ubuntu, `libedit` on Nix, e.g. `nix-shell -p libedit`).

```sh
make                      # builds ./min-shell
./min-shell               # interactive mode
./min-shell < script.txt  # reads commands from a file, no prompt
make clean
```

The `Makefile` builds with `-Wall -Wextra -Werror` plus AddressSanitizer and UBSan, to catch memory errors during development.

## Features

### Commands and builtins

- Runs programs by searching `PATH` (without `execvp`), or by path when the name contains `/`.
- An unknown command prints `command not found` and sets status 127.
- Builtins:

| Builtin | What it does |
|---|---|
| `cd [dir]` | no argument goes to `$HOME`; `cd -` goes back to the previous directory; updates `PWD` and `OLDPWD` |
| `pwd` | prints the current directory |
| `exit [n]` | exits with `n` or with the last status |
| `export [NAME=value ...]` | sets variables; with no arguments, lists the environment |
| `unset NAME ...` | removes variables |
| `jobs` | lists jobs and whether they are running or stopped |
| `fg [%n]` / `bg [%n]` | brings a job to the foreground / resumes it in the background |
| `kill [-SIGNAL] pid\|%n ...` | sends a signal to a process or to a whole job |

### Redirection and pipes

```sh
cmd > file     cmd >> file     cmd < file     cmd 2> errors
cmd > file 2>&1                # stdout and stderr to the same file
a | b | c                      # up to 16 commands
```

Redirection also works with builtins (`pwd > f`, `jobs > f`).

### Command lists

```sh
make; ./test              # runs both
make && ./test            # runs the second only if the first succeeds
./test || echo failed     # runs the second only if the first fails
sleep 10 & echo hi        # & also separates commands
```

The whole line is checked before anything runs, so a syntax error at the end keeps the beginning from executing. Ctrl+C stops the rest of the line.

### Expansions

| Form | Result |
|---|---|
| `$NAME`, `${NAME}` | the variable's value |
| `$?` | status of the last command |
| `$$` | the shell's pid |
| `$!` | pid of the last background job |
| `*`, `?`, `[abc]` | file names (glob); with no match, the pattern is kept as is |

An unquoted variable's value is split into words on whitespace.

### Quotes and escapes

- `'...'`: everything is literal.
- `"..."`: expands `$`, but no globbing or word splitting; `\"`, `\\` and `\$` are escapes.
- `\` outside quotes escapes the next character.
- `""` is an empty argument.

### Variables

```sh
X=1                  # sets it in the shell
NAME=value command   # sets it for that command only
export X=1
unset X
```

### Line editing and history

Uses `libedit` with Emacs-style key bindings: the arrow keys move through history and you can edit in the middle of the line. History keeps up to 1000 lines and is saved in `~/.adsh_history`.

### Signals and job control

- **Ctrl+C:** kills the foreground command; the shell survives. At the prompt, it discards the typed line.
- **Ctrl+\\:** kills the foreground command; the shell ignores it.
- **Ctrl+Z:** stops the foreground job; resume it with `fg` or `bg`.
- **`cmd &`:** runs in the background. The shell reports when a job finishes or stops, for example when it tries to read from the terminal.
- **Process groups:** each pipeline gets its own process group, and the shell hands the terminal to the foreground group. Outside a terminal (scripts), job control is off.

## Layout

| File | Role |
|---|---|
| `src/main.c` | main loop: reads the line, splits it on `;` `&&` `\|\|` `&`, checks it and runs each part |
| `src/input.c` | line input: `libedit` on a terminal, `getline` otherwise; Ctrl+C at the prompt |
| `src/lexer.c` | splits the line into tokens; handles quotes, escapes, `$` and globs |
| `src/parser.c` | turns tokens into a pipeline of `struct cmd` (argv and redirections) |
| `src/exec.c` | `fork`/`exec`, `PATH` search, pipes, redirections, builtins with redirection |
| `src/jobs.c` | job table, waiting with `WUNTRACED`, process groups, `fg`/`bg`/`kill` |
| `src/builtins.c` | builtin table and variable assignment |

## Limitations

As a learning project, some things were left out:

- No config file (`.rc`) and no `if`, `for`, `while` or functions.
- No subshells `( )`, command substitution `$( )` or heredocs `<<`.
- Only `2>&1` among the fd-duplication forms (no `>&2`, `&>`, `3>`).
- No shell-local variables: every variable you set goes into the children's environment.
- A word that mixes quoted and unquoted glob characters (`"*"*.c`) is globbed as a whole.
- `NAME=value builtin` runs the builtin in a child process, so `X=1 cd /tmp` does not change directory.
- Fixed limits: 64 tokens per command list part, 16 commands per pipeline, 32 jobs and 8192 bytes of expanded words per part.
