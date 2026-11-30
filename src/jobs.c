#include "shell.h"

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <unistd.h>

struct job {
    pid_t group;
    size_t remaining;
    int stopped;
    struct job *next;
};

static volatile sig_atomic_t interrupted;

static void child_changed(int signo)
{
    (void)signo;
}

static void interrupt_input(int signo)
{
    (void)signo;
    interrupted = 1;
}

static int set_handler(int signo, void (*handler)(int))
{
    struct sigaction action = { .sa_handler = handler };
    sigemptyset(&action.sa_mask);
    return sigaction(signo, &action, NULL);
}

static const int terminal_signals[] = { SIGQUIT, SIGTSTP, SIGTTIN, SIGTTOU };

static int setup_terminal(struct shell *shell)
{
    if (set_handler(SIGTTIN, SIG_DFL) < 0)
        return -1;

    pid_t group = getpgrp();
    pid_t foreground;
    while ((foreground = tcgetpgrp(STDIN_FILENO)) != group) {
        if (foreground < 0 || kill(-group, SIGTTIN) < 0)
            return -1;
        group = getpgrp();
    }

    for (size_t i = 0; i < sizeof(terminal_signals) / sizeof(*terminal_signals); ++i)
        if (set_handler(terminal_signals[i], SIG_IGN) < 0)
            return -1;
    if (set_handler(SIGINT, interrupt_input) < 0)
        return -1;

    shell->group = getpid();
    if (group != shell->group && setpgid(0, shell->group) < 0)
        return -1;
    return tcsetpgrp(STDIN_FILENO, shell->group);
}

int shell_init(struct shell *shell)
{
    if (shell->interactive && tcgetpgrp(STDIN_FILENO) < 0 && errno == ENOTTY)
        shell->interactive = 0;
    if (shell->interactive && setup_terminal(shell) < 0)
        return -1;

    sigset_t blocked;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGCHLD);
    if (shell->interactive)
        sigaddset(&blocked, SIGINT);
    if (sigprocmask(SIG_BLOCK, &blocked, &shell->original_mask) < 0)
        return -1;
    shell->input_mask = shell->original_mask;
    sigdelset(&shell->input_mask, SIGCHLD);
    if (shell->interactive)
        sigdelset(&shell->input_mask, SIGINT);

    return set_handler(SIGCHLD, child_changed);
}

int reset_child_signals(const struct shell *shell)
{
    if (set_handler(SIGCHLD, SIG_DFL) < 0 || set_handler(SIGPIPE, SIG_DFL) < 0)
        return -1;
    if (shell->interactive) {
        for (size_t i = 0; i < sizeof(terminal_signals) / sizeof(*terminal_signals); ++i)
            if (set_handler(terminal_signals[i], SIG_DFL) < 0)
                return -1;
        if (set_handler(SIGINT, SIG_DFL) < 0)
            return -1;
    }
    return sigprocmask(SIG_SETMASK, &shell->input_mask, NULL);
}

struct job *allocate_job(void)
{
    return malloc(sizeof(struct job));
}

void remember_job(struct shell *shell, struct job *job, pid_t group, size_t remaining, int stopped)
{
    job->group = group;
    job->remaining = remaining;
    job->stopped = stopped;
    job->next = shell->jobs;
    shell->jobs = job;
}

void reap_jobs(struct shell *shell)
{
    struct job **link = &shell->jobs;
    while (*link) {
        struct job *job = *link;
        while (job->remaining) {
            int status;
            pid_t pid = waitpid(-job->group, &status, WNOHANG | WUNTRACED | WCONTINUED);
            if (pid > 0) {
                if (WIFSTOPPED(status))
                    job->stopped = 1;
                else if (WIFCONTINUED(status))
                    job->stopped = 0;
                else
                    --job->remaining;
            } else if (pid < 0 && errno == ECHILD)
                job->remaining = 0;
            else
                break;
        }
        if (job->remaining) {
            link = &job->next;
        } else {
            *link = job->next;
            free(job);
        }
    }
}

void shell_cleanup(struct shell *shell)
{
    reap_jobs(shell);
    while (shell->jobs) {
        struct job *job = shell->jobs;
        shell->jobs = job->next;
        if (job->stopped) {
            (void)kill(-job->group, SIGHUP);
            (void)kill(-job->group, SIGCONT);
        }
        free(job);
    }
}

ssize_t read_shell_line(struct shell *shell, char **buffer, size_t *capacity)
{
    size_t length = 0;
    while (1) {
        reap_jobs(shell);
        if (interrupted) {
            interrupted = 0;
            errno = EINTR;
            return -1;
        }
        fd_set fd;
        FD_ZERO(&fd);
        FD_SET(STDIN_FILENO, &fd);
        if (pselect(STDIN_FILENO + 1, &fd, NULL, NULL, NULL, &shell->input_mask) < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }

        if (interrupted)
            continue;
        char ch;
        ssize_t result = read(STDIN_FILENO, &ch, 1);
        if (result < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (result == 0 && length == 0) {
            errno = 0;
            return -1;
        }

        if (*capacity - length < 2) {
            if (*capacity > (size_t)SSIZE_MAX / 2) {
                errno = EOVERFLOW;
                return -1;
            }
            size_t next = *capacity ? *capacity * 2 : 256;
            char *grown = realloc(*buffer, next);
            if (!grown)
                return -1;
            *buffer = grown;
            *capacity = next;
        }
        if (result == 0)
            break;
        (*buffer)[length++] = ch;
        if (ch == '\n')
            break;
    }
    (*buffer)[length] = '\0';
    return (ssize_t)length;
}
