#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static void child_error(const char *context)
{
    perror(context);
    _exit(1);
}

static void attach_fd(int source, int target)
{
    if (dup2(source, target) < 0)
        child_error("simplesh: dup2");
}

/* Keep internal pipes separate from stdin, stdout and stderr. */
static int create_pipe(int ends[2])
{
    if (pipe(ends) < 0)
        return -1;
    for (size_t i = 0; i < 2; ++i) {
        if (ends[i] > STDERR_FILENO)
            continue;
        int fd = fcntl(ends[i], F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        if (fd < 0) {
            int error = errno;
            close(ends[0]);
            close(ends[1]);
            errno = error;
            return -1;
        }
        close(ends[i]);
        ends[i] = fd;
    }
    return 0;
}

static void run_stage(struct shell *shell, const struct invocation *invocation,
                      pid_t group, int grouped, int background,
                      const int gate[2], int previous, const int next[2])
{
    if ((grouped && setpgid(0, group) < 0) || reset_child_signals(shell) < 0)
        child_error("simplesh: child setup");

    close(gate[1]);
    char unused;
    ssize_t result;
    do {
        result = read(gate[0], &unused, 1);
    } while (result < 0 && errno == EINTR);
    if (result < 0)
        child_error("simplesh: start pipeline");
    close(gate[0]);

    if (previous >= 0) {
        attach_fd(previous, STDIN_FILENO);
        close(previous);
    } else if (background && !shell->interactive) {
        int fd = open("/dev/null", O_RDONLY);
        if (fd < 0)
            child_error("simplesh: /dev/null");
        attach_fd(fd, STDIN_FILENO);
        if (fd != STDIN_FILENO)
            close(fd);
    }
    if (next[1] >= 0) {
        close(next[0]);
        attach_fd(next[1], STDOUT_FILENO);
        close(next[1]);
    }

    if (apply_redirections(invocation) < 0)
        _exit(1);
    int status = run_child(shell, invocation->argc, invocation->argv);
    if (fflush(stdout) == EOF && status == 0)
        status = 1;
    _exit(status);
}

static pid_t wait_child(pid_t pid, int *status, int flags)
{
    pid_t child;
    do {
        child = waitpid(pid, status, flags);
    } while (child < 0 && errno == EINTR);
    return child;
}

static int wait_foreground(struct shell *shell, struct job *job, const pid_t *pids,
                           size_t count, const struct termios *modes)
{
    pid_t group = pids[0];
    pid_t last = pids[count - 1];
    size_t remaining = count;
    int result = 1;
    int stopped = 0;
    int interrupted = 0;
    int terminated = 0;

    while (remaining) {
        int status;
        pid_t target = shell->interactive ? -group : pids[count - remaining];
        reap_jobs(shell);
        int flags = WNOHANG | (shell->interactive ? WUNTRACED : 0);
        pid_t pid = wait_child(target, &status, flags);
        if (pid == 0) {
            /* SIGCHLD stays blocked until this atomic wait. */
            (void)sigsuspend(&shell->input_mask);
            continue;
        }
        if (pid < 0) {
            perror("simplesh: waitpid");
            break;
        }
        if (WIFSTOPPED(status)) {
            (void)kill(-group, SIGSTOP);
            stopped = 1;
            result = 128 + WSTOPSIG(status);
            break;
        }
        --remaining;
        if (WIFSIGNALED(status)) {
            terminated = 1;
            if (WTERMSIG(status) == SIGINT || WTERMSIG(status) == SIGQUIT)
                interrupted = 1;
        }
        if (pid == last)
            result = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }

    if (shell->interactive) {
        if (tcsetpgrp(STDIN_FILENO, shell->group) < 0)
            perror("simplesh: restore foreground");
        if (modes && (stopped || terminated))
            (void)tcsetattr(STDIN_FILENO, TCSADRAIN, modes);
        if (stopped || interrupted)
            fputc('\n', stderr);
    }
    if (stopped) {
        remember_job(shell, job, group, remaining, 1);
        fprintf(stderr, "[%ld] stopped\n", (long)group);
    } else {
        free(job);
    }
    return result;
}

static int run_pipeline(struct shell *shell, const struct invocation *commands,
                        size_t count, int background)
{
    const struct shell_command *command = find_command(commands[0].argv[0]);
    if (count == 1 && !background && command && command->in_parent)
        return run_parent_command(shell, command, &commands[0]);

    int grouped = background || shell->interactive;
    struct job *job = grouped ? allocate_job() : NULL;
    pid_t *pids = calloc(count, sizeof(*pids));
    int result = 1;
    if ((grouped && !job) || !pids) {
        perror("simplesh: allocate pipeline");
        goto done;
    }

    int gate[2];
    if (create_pipe(gate) < 0) {
        perror("simplesh: start pipe");
        goto done;
    }

    size_t started = 0;
    int previous = -1;
    pid_t group = 0;
    int next[2] = { -1, -1 };
    for (size_t i = 0; i < count; ++i) {
        if (i + 1 < count && create_pipe(next) < 0) {
            perror("simplesh: pipe");
            next[0] = next[1] = -1;
            goto abort_pipeline;
        }

        pid_t pid = fork();
        if (pid < 0) {
            perror("simplesh: fork");
            goto abort_pipeline;
        }
        if (pid == 0)
            run_stage(shell, &commands[i], group, grouped, background, gate, previous, next);

        pids[started++] = pid;
        if (grouped) {
            if (group == 0)
                group = pid;
            if (setpgid(pid, group) < 0) {
                perror("simplesh: setpgid");
                goto abort_pipeline;
            }
        }
        if (previous >= 0)
            close(previous);
        if (next[1] >= 0)
            close(next[1]);
        previous = next[0];
        next[0] = next[1] = -1;
    }

    struct termios modes;
    const struct termios *saved = NULL;
    if (shell->interactive && !background) {
        if (tcgetattr(STDIN_FILENO, &modes) == 0)
            saved = &modes;
        if (tcsetpgrp(STDIN_FILENO, group) < 0) {
            perror("simplesh: give foreground");
            goto abort_pipeline;
        }
    }

    close(gate[0]);
    close(gate[1]);
    if (background) {
        remember_job(shell, job, group, count, 0);
        if (shell->interactive)
            fprintf(stderr, "[%ld] started\n", (long)group);
        result = 0;
    } else {
        result = wait_foreground(shell, job, pids, count, saved);
    }
    job = NULL;
    goto done;

abort_pipeline:
    for (size_t i = 0; i < started; ++i)
        (void)kill(pids[i], SIGKILL);
    close(gate[0]);
    close(gate[1]);
    if (previous >= 0)
        close(previous);
    if (next[0] >= 0) {
        close(next[0]);
        close(next[1]);
    }
    for (size_t i = 0; i < started; ++i)
        (void)wait_child(pids[i], NULL, 0);

done:
    free(job);
    free(pids);
    return result;
}

int run_line(struct shell *shell, const struct command_line *line)
{
    if (line->count == 0)
        return shell->last_status;

    int background = line->tokens[line->count - 1].kind == AMPERSAND;
    size_t count = line->count - background;
    size_t stages = 1;
    for (size_t i = 0; i < count; ++i)
        if (line->tokens[i].kind == PIPE)
            ++stages;

    char **argv = calloc(count + 1, sizeof(*argv));
    struct redirection *redirects = calloc(count + 1, sizeof(*redirects));
    struct invocation *commands = calloc(stages, sizeof(*commands));
    int status = 1;
    if (!argv || !redirects || !commands) {
        perror("simplesh: calloc");
        goto done;
    }

    status = 2;
    struct invocation *command = commands;
    size_t arg = 0;
    size_t redirect = 0;
    command->argv = argv;
    command->redirects = redirects;
    for (size_t i = 0; i < count; ++i) {
        const struct token *token = &line->tokens[i];
        if (token->kind == WORD) {
            argv[arg++] = token->word;
            ++command->argc;
        } else if (token->kind == INPUT || token->kind == OUTPUT) {
            if (++i == count || line->tokens[i].kind != WORD) {
                fprintf(stderr, "simplesh: expected a filename after redirection\n");
                goto done;
            }
            redirects[redirect++] = (struct redirection) {
                .kind = token->kind, .path = line->tokens[i].word
            };
            ++command->redirect_count;
        } else if (token->kind == PIPE && command->argc) {
            ++command;
            command->argv = &argv[++arg];
            command->redirects = &redirects[redirect];
        } else {
            fprintf(stderr, "simplesh: unexpected operator\n");
            goto done;
        }
    }
    if (command->argc == 0) {
        fprintf(stderr, "simplesh: missing command\n");
        goto done;
    }
    status = run_pipeline(shell, commands, stages, background);

done:
    free(commands);
    free(redirects);
    free(argv);
    return status;
}
