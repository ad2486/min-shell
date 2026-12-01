# Shell em C — roteiro

Mapa de etapas para construir um shell Unix do zero em C. Cada etapa termina com algo que funciona e pode ser testado antes de seguir.

---

## Antes de começar

**Leitura mínima (OSTEP):**

| Cap. | Título                   | Pra quê                                                                    |
| ---- | ------------------------ | -------------------------------------------------------------------------- |
| 4    | Processes                | O que é processo, estados, PCB                                             |
| 5    | Process API              | `fork`, `exec`, `wait` — **o capítulo central**                            |
| 6    | Limited Direct Execution | Syscalls, traps, modo usuário vs kernel (contexto)                         |
| 39   | Files and Directories    | File descriptors, `open`/`read`/`write`, tabela de arquivos abertos, `dup` |

O resto do livro não é pré-requisito.

**Ambiente:**

- Linux (NixOS) e macOS funcionam — tudo aqui é POSIX. Linux é mais confortável pra debug (`strace`, `/proc`).
- Compile sempre com: `cc -Wall -Wextra -Werror -g -fsanitize=address,undefined`
- Tenha um `Makefile` desde o começo.
- Ferramentas úteis: `gdb`/`lldb`, `valgrind` (Linux), `strace` (Linux) / `dtruss` (macOS, chato por causa do SIP).

**Estrutura sugerida de arquivos:**

```
src/
  main.c       # loop principal
  lexer.c      # linha -> tokens
  parser.c     # tokens -> estrutura de comando
  exec.c       # fork/exec/pipes/redirecionamento
  builtins.c   # cd, exit, pwd...
  jobs.c       # (etapa 6+) controle de processos em background
include/
tests/
Makefile
```

Não precisa nascer assim — mas separar _parsing_ de _execução_ cedo evita reescrever tudo na etapa 5.

---

## Etapa 1 — REPL básico

**Objetivo:** prompt que lê linhas, quebra em palavras e sai com `exit` ou Ctrl+D.

**Conceitos:** stdin, EOF, alocação dinâmica de strings.

**Funções:** `getline`, `strtok_r` (ou tokenizer próprio), `free`.

**Passos:**

1. Loop: imprime `mysh> `, chama `getline`, sai do loop se retornar `-1` (EOF/Ctrl+D).
2. Remove o `\n` final.
3. Quebra a linha em tokens por espaço/tab, montando um `char **argv` terminado em `NULL` (formato que o `execvp` vai exigir).
4. Linha vazia → volta pro prompt.
5. `exit` → sai.

**Armadilhas:**

- `getline` aloca/realoca o buffer; um único `free` no final.
- `fflush(stdout)` depois do prompt (não tem `\n`, então pode ficar no buffer).
- `strtok` não é reentrante — prefira `strtok_r` ou escreva o seu.

**Teste:** `echo -e "a b c\nexit" | ./mysh` deve processar e sair.

**Extra:** modo batch — `./mysh script.txt` lê comandos do arquivo em vez do terminal (sem prompt).

---

## Etapa 2 — Executar comandos externos

**Objetivo:** `ls -la`, `echo oi`, `cat arquivo` funcionando.

**Conceitos:** `fork` duplica o processo; `exec` substitui a imagem do processo; `wait` sincroniza e coleta o status. Por que são chamadas separadas (OSTEP cap. 5, seção sobre "why? motivating the API").

**Funções:** `fork`, `execvp` → depois `execv`, `waitpid`, `WIFEXITED`/`WEXITSTATUS`, `perror`.

**Passos:**

1. `fork()`. No filho: `execvp(argv[0], argv)`. Se o exec retornar, deu erro → `perror` e `_exit(127)`.
2. No pai: `waitpid(pid, &status, 0)`.
3. Guarde o status de saída do último comando (vai servir pro `$?` depois).
4. **Depois que funcionar**, troque `execvp` por `execv` + busca manual no `PATH`: `getenv("PATH")`, quebra por `:`, monta `dir/cmd`, testa com `access(path, X_OK)`.
5. Se o comando contém `/`, não busca no PATH — executa direto.

**Armadilhas:**

- No filho, use `_exit`, não `exit` (evita flush duplicado de buffers do stdio herdados do pai).
- Tratar `fork` retornando `-1`.
- Mensagem de "command not found" deve ir pra `stderr`.

**Teste:** `ls`, `/bin/ls`, `comando_que_nao_existe`, `false` (status 1), `true` (status 0).

---

## Etapa 3 — Builtins

**Objetivo:** `cd`, `pwd`, `exit [n]`, e opcionalmente `export`/`unset`.

**Conceito-chave:** por que `cd` não pode ser um programa externo — ele mudaria o diretório do _filho_, que morre logo depois. Builtins alteram o estado do próprio shell, então rodam no processo do shell, sem `fork`.

**Funções:** `chdir`, `getcwd`, `setenv`, `unsetenv`.

**Passos:**

1. Tabela de builtins: array de `{ "nome", função }`. Antes de forkar, verifica se `argv[0]` está na tabela.
2. `cd` sem argumento → `$HOME`. `cd -` → `$OLDPWD` (atualize `PWD` e `OLDPWD`).
3. `exit` sem argumento sai com o status do último comando; com argumento, sai com `atoi(argv[1])`.

**Armadilhas:**

- Erros do `chdir` (diretório inexistente, sem permissão) → `perror`, não sair do shell.

**Teste:** `cd /tmp && pwd` (quando tiver `&&`) ou em duas linhas; `cd` sozinho; `cd naoexiste`.

---

## Etapa 4 — Redirecionamento

**Objetivo:** `ls > out.txt`, `ls >> out.txt`, `sort < in.txt`, `cmd 2> err.txt`.

**Conceitos:** file descriptors 0/1/2; a tabela de fds é herdada no `fork` e preservada no `exec`; `dup2(fd, 1)` faz o fd 1 apontar pro mesmo arquivo aberto que `fd`. É exatamente aqui que a separação `fork`/`exec` brilha: o filho arruma os fds _entre_ o fork e o exec.

**Funções:** `open` (`O_WRONLY|O_CREAT|O_TRUNC`, `O_APPEND`, `O_RDONLY`), `dup2`, `close`.

**Passos:**

1. **Hora de ter um parser de verdade.** Defina uma struct, ex.:
   ```c
   struct cmd {
       char **argv;
       char *in_file;
       char *out_file;
       int   append;
       char *err_file;
   };
   ```
   O parser remove `>`, `<`, `>>`, `2>` e seus alvos do `argv`.
2. No filho, antes do exec: abre o arquivo, `dup2` pro fd certo, `close` no fd original.
3. Permissões do arquivo criado: `0644`.

**Armadilhas:**

- Fazer o redirecionamento no **filho**, nunca no pai (senão o shell perde o próprio stdout).
- Se o `open` falhar, o filho imprime erro e `_exit(1)` — não executa o comando.
- `ls >out` (sem espaço) — o tokenizer precisa separar operadores de palavras.

**Teste:** `echo oi > a.txt; cat a.txt; echo tchau >> a.txt; cat < a.txt; ls naoexiste 2> err.txt`.

---

## Etapa 5 — Pipes

**Objetivo:** `ls | wc -l`, depois `cat f | grep x | sort | uniq -c` (N estágios).

**Conceitos:** `pipe(fds)` cria dois fds — `fds[0]` leitura, `fds[1]` escrita. O leitor só recebe EOF quando **todos** os fds de escrita daquele pipe estiverem fechados, em todos os processos.

**Funções:** `pipe`, `dup2`, `close`, `fork`, `waitpid`.

**Passos:**

1. Parser: a linha vira uma lista/array de `struct cmd` separados por `|` (um _pipeline_).
2. Dois comandos primeiro: cria o pipe, forka o primeiro (stdout → `fds[1]`), forka o segundo (stdin → `fds[0]`), **pai fecha os dois fds**, espera os dois filhos.
3. Generaliza pra N: em loop, cada comando `i` lê do pipe `i-1` e escreve no pipe `i`. Guarde o fd de leitura do pipe anterior numa variável (`prev_read`).
4. Redirecionamento continua valendo: `cat < in | sort > out`.
5. Status do pipeline = status do último comando.

**Armadilhas (a principal fonte de bugs do projeto inteiro):**

- **fd vazado = pipeline travado.** Se o pai ou algum filho esquecer um `fds[1]` aberto, o `wc` espera EOF pra sempre. Regra: depois de cada `dup2`, feche os fds originais; no pai, feche tudo que já foi entregue aos filhos.
- Esperar **todos** os filhos, não só o último.
- Debug: `ls -l /proc/<pid>/fd` (Linux) mostra os fds abertos de um processo travado.

**Teste:** `ls | wc -l`, `yes | head -5` (testa se o `yes` morre com SIGPIPE quando o `head` fecha), `cat /dev/urandom | head -c 100 | wc -c`.

---

## Etapa 6 — Background e processos zumbis

**Objetivo:** `sleep 10 &` volta o prompt na hora; o shell avisa quando o processo termina.

**Conceitos:** processo zumbi (terminou, mas o pai ainda não chamou `wait`); `WNOHANG`.

**Funções:** `waitpid(-1, &status, WNOHANG)`.

**Passos:**

1. Parser reconhece `&` no fim da linha.
2. Background: forka, não espera, imprime `[1] <pid>`, guarda numa lista de jobs.
3. Antes de cada prompt: loop de `waitpid(-1, &st, WNOHANG)` até retornar 0 ou -1, imprimindo `[1]+ Done ...` pros que terminaram.
4. Builtin `jobs` lista os ativos.

**Armadilhas:**

- Sem o passo 3, `ps` vai mostrar zumbis (`<defunct>`) acumulando.
- O `waitpid` do comando em foreground deve esperar o pid específico, não `-1` (senão pode coletar um job de background por engano).

**Teste:** `sleep 3 &`, roda outros comandos, depois de 3s dá Enter e vê o aviso; `ps` não mostra `<defunct>`.

---

## Etapa 7 — Sinais

**Objetivo:** Ctrl+C mata o comando rodando, não o shell. Ctrl+\ idem.

**Conceitos:** sinais, handlers, disposição herdada no `fork` e resetada no `exec` (handlers voltam pro padrão; `SIG_IGN` é mantido!), funções async-signal-safe.

**Funções:** `sigaction`, `signal`, `kill`, `sigprocmask`.

**Passos:**

1. No shell: ignore `SIGINT` e `SIGQUIT` (ou instale um handler que só imprime nova linha + prompt).
2. No filho, **antes do exec**: restaure `SIGINT`/`SIGQUIT` para `SIG_DFL` (senão o comando herda o `SIG_IGN` e fica imune ao Ctrl+C).
3. Opcional: trocar o polling da etapa 6 por um handler de `SIGCHLD`. Se fizer, estude `sigprocmask` pra evitar condição de corrida entre o `fork` e o registro do job.

**Armadilhas:**

- Dentro de handler só funções async-signal-safe (`write` sim, `printf` não). Lista em `man 7 signal-safety`.
- `getline` pode retornar `-1` com `errno == EINTR` quando um sinal chega — não é EOF. Use `SA_RESTART` no `sigaction` ou trate o caso.

**Teste:** `sleep 100` + Ctrl+C → volta pro prompt; Ctrl+C no prompt vazio → shell continua vivo.

---

## Etapa 8 — Extras (escolha o que der vontade)

| Feature                          | O que envolve                                                    | Dificuldade                 |
| -------------------------------- | ---------------------------------------------------------------- | --------------------------- |
| Aspas `'...'` e `"..."`          | Tokenizer vira máquina de estados                                | Média                       |
| Expansão `$VAR`, `$?`            | Pós-processar tokens com `getenv`                                | Baixa                       |
| `;`, `&&`, `\|\|`                | Parser vira lista de pipelines com operadores                    | Média                       |
| Histórico / edição de linha      | `readline`/`libedit`, ou modo raw do terminal na mão (`termios`) | Baixa (lib) / Alta (na mão) |
| Job control (`fg`, `bg`, Ctrl+Z) | Process groups, `setpgid`, `tcsetpgrp`, `SIGTSTP`, `SIGCONT`     | Alta                        |
| Globbing `*.c`                   | `glob(3)`                                                        | Baixa                       |
| Heredoc `<<`                     | Pipe ou arquivo temporário                                       | Média                       |
| Subshell `( ... )`               | Parser recursivo + fork                                          | Alta                        |

Job control é o "chefão" — o manual da glibc tem um shell de exemplo completo pra isso (ver fontes).

---

## Fontes

### Livros / capítulos

- **OSTEP** (grátis): https://pages.cs.wisc.edu/~remzi/OSTEP/
  - Cap. 4 `cpu-intro.pdf`, cap. 5 `cpu-api.pdf`, cap. 6 `cpu-mechanisms.pdf`, cap. 39 `file-intro.pdf`
- **The Linux Programming Interface** (Michael Kerrisk) — referência definitiva. Caps. de processos (24–28), sinais (20–22), pipes (44), sessões e job control (34).
- **CS:APP** (Bryant & O'Hallaron) — cap. 8, _Exceptional Control Flow_: processos, sinais e um mini shell. A lab "Shell Lab" (tsh) é um ótimo exercício de sinais/job control: http://csapp.cs.cmu.edu/3e/labs.html

### Projetos com especificação (pra usar como guia ou validar)

- **OSTEP projects — `processes-shell` (wish)**: spec + testes automatizados. https://github.com/remzi-arpacidusseau/ostep-projects/tree/master/processes-shell
- **Purdue — "Writing Your Own Shell"** (cap. de livro, cobre parser com lex/yacc, pipes, sinais): https://www.cs.purdue.edu/homes/grr/SystemsProgrammingBook/Book/Chapter5-WritingYourOwnShell.pdf

### Tutoriais

- **Stephen Brennan — "Tutorial: Write a Shell in C"**: bom pra etapas 1–3. https://brennan.io/2015/01/16/write-a-shell-in-c/
- **GNU libc manual — Implementing a Job Control Shell** (etapa 8, job control): https://www.gnu.org/software/libc/manual/html_node/Implementing-a-Shell.html

### Referência

- **Man pages** (`man 2 fork`, `man 2 execve`, `man 2 pipe`, `man 2 dup2`, `man 2 waitpid`, `man 2 sigaction`, `man 7 signal`, `man 7 signal-safety`, `man 7 pipe`). Online: https://man7.org/linux/man-pages/
- **POSIX — Shell Command Language** (como um shell "de verdade" deve se comportar; útil a partir da etapa 8): https://pubs.opengroup.org/onlinepubs/9699919799/utilities/V3_chap02.html

### Código pra ler depois de fazer o seu

- **dash** (Debian Almquist shell) — shell POSIX pequeno e legível.
- **xv6** (`sh.c`) — shell de ~500 linhas do SO educacional do MIT, parser recursivo elegante: https://github.com/mit-pdos/xv6-riscv/blob/riscv/user/sh.c
