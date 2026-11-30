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

static int wait_foreground(struct shell *shell, struct job *job, pid_t pid,
                           const struct termios *modes)
{
    int status;
    int result = 1;
    int stopped = 0;
    while (waitpid(pid, &status, WUNTRACED) < 0) {
        if (errno != EINTR) {
            perror("simplesh: waitpid");
            goto restore_terminal;
        }
    }

    if (WIFEXITED(status)) {
        result = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result = 128 + WTERMSIG(status);
        if (shell->interactive && (WTERMSIG(status) == SIGINT || WTERMSIG(status) == SIGQUIT))
            fputc('\n', stderr);
    } else if (WIFSTOPPED(status)) {
        result = 128 + WSTOPSIG(status);
        stopped = 1;
        if (shell->interactive)
            (void)kill(-pid, SIGSTOP);
    }

restore_terminal:
    if (shell->interactive) {
        if (tcsetpgrp(STDIN_FILENO, shell->group) < 0)
            perror("simplesh: restore foreground");
        if (modes && (stopped || result >= 128))
            (void)tcsetattr(STDIN_FILENO, TCSADRAIN, modes);
    }
    if (stopped && shell->interactive) {
        remember_job(shell, job, pid, 1, 1);
        fprintf(stderr, "\n[%ld] stopped\n", (long)pid);
    } else {
        free(job);
    }
    return result;
}

static int run_command(struct shell *shell, const struct invocation *invocation, int background)
{
    const struct shell_command *command = find_command(invocation->argv[0]);
    if (!background && command && command->in_parent)
        return run_parent_command(shell, command, invocation);

    int grouped = background || shell->interactive;
    struct job *job = grouped ? allocate_job() : NULL;
    if (grouped && !job) {
        perror("simplesh: malloc");
        return 1;
    }

    int foreground = shell->interactive && !background;
    int gate[2] = { -1, -1 };
    if (foreground && pipe(gate) < 0) {
        perror("simplesh: pipe");
        free(job);
        return 1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("simplesh: fork");
        if (foreground) {
            close(gate[0]);
            close(gate[1]);
        }
        free(job);
        return 1;
    }
    if (pid == 0) {
        if ((grouped && setpgid(0, 0) < 0) || reset_child_signals(shell) < 0)
            child_error("simplesh: child setup");
        if (foreground) {
            close(gate[1]);
            char unused;
            ssize_t result;
            do {
                result = read(gate[0], &unused, 1);
            } while (result < 0 && errno == EINTR);
            if (result < 0)
                child_error("simplesh: wait for foreground");
            close(gate[0]);
        }
        if (background && !shell->interactive) {
            int fd = open("/dev/null", O_RDONLY);
            if (fd < 0 || dup2(fd, STDIN_FILENO) < 0)
                child_error("simplesh: /dev/null");
            if (fd != STDIN_FILENO)
                close(fd);
        }
        if (apply_redirections(invocation) < 0)
            _exit(1);
        int status = run_child(shell, invocation->argc, invocation->argv);
        if (fflush(stdout) == EOF && status == 0)
            status = 1;
        _exit(status);
    }

    if (grouped)
        (void)setpgid(pid, pid);
    if (background) {
        remember_job(shell, job, pid, 1, 0);
        if (shell->interactive)
            fprintf(stderr, "[%ld] started\n", (long)pid);
        return 0;
    }

    struct termios modes;
    const struct termios *saved = NULL;
    if (foreground) {
        if (tcgetattr(STDIN_FILENO, &modes) == 0)
            saved = &modes;
        close(gate[0]);
        if (tcsetpgrp(STDIN_FILENO, pid) < 0) {
            perror("simplesh: give foreground");
            (void)kill(pid, SIGKILL);
        }
        close(gate[1]);
    }
    return wait_foreground(shell, job, pid, saved);
}

int run_line(struct shell *shell, const struct command_line *line)
{
    if (line->count == 0)
        return shell->last_status;

    int background = line->tokens[line->count - 1].kind == AMPERSAND;
    size_t count = line->count - background;
    if (count == 0) {
        fprintf(stderr, "simplesh: missing command before &\n");
        return 2;
    }
    struct invocation invocation = {
        .argv = calloc(count + 1, sizeof(char *)),
        .redirects = calloc(count, sizeof(struct redirection))
    };
    int status = 1;
    if (!invocation.argv || !invocation.redirects) {
        perror("simplesh: calloc");
        goto done;
    }

    status = 2;
    for (size_t i = 0; i < count; ++i) {
        const struct token *token = &line->tokens[i];
        if (token->kind == WORD) {
            invocation.argv[invocation.argc++] = token->word;
        } else if (token->kind == INPUT || token->kind == OUTPUT) {
            if (++i == count || line->tokens[i].kind != WORD) {
                fprintf(stderr, "simplesh: expected a filename after redirection\n");
                goto done;
            }
            invocation.redirects[invocation.redirect_count++] = (struct redirection) {
                .kind = token->kind, .path = line->tokens[i].word
            };
        } else {
            fprintf(stderr, "simplesh: unexpected operator\n");
            goto done;
        }
    }
    if (invocation.argc == 0) {
        fprintf(stderr, "simplesh: missing command\n");
        goto done;
    }
    status = run_command(shell, &invocation, background);

done:
    free(invocation.redirects);
    free(invocation.argv);
    return status;
}
