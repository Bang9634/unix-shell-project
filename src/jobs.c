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
    struct job *next;
};

static void child_changed(int signo)
{
    (void)signo;
}

int shell_init(struct shell *shell)
{
    sigset_t blocked;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGCHLD);
    if (sigprocmask(SIG_BLOCK, &blocked, &shell->original_mask) < 0)
        return -1;
    shell->input_mask = shell->original_mask;
    sigdelset(&shell->input_mask, SIGCHLD);

    struct sigaction action = { .sa_handler = child_changed, .sa_flags = SA_NOCLDSTOP };
    sigemptyset(&action.sa_mask);
    return sigaction(SIGCHLD, &action, NULL);
}

int restore_child_mask(const struct shell *shell)
{
    return sigprocmask(SIG_SETMASK, &shell->input_mask, NULL);
}

struct job *allocate_job(void)
{
    return malloc(sizeof(struct job));
}

void remember_job(struct shell *shell, struct job *job, pid_t group, size_t remaining)
{
    job->group = group;
    job->remaining = remaining;
    job->next = shell->jobs;
    shell->jobs = job;
}

static void reap_jobs(struct shell *shell)
{
    struct job **link = &shell->jobs;
    while (*link) {
        struct job *job = *link;
        while (job->remaining) {
            pid_t pid = waitpid(-job->group, NULL, WNOHANG);
            if (pid > 0)
                --job->remaining;
            else if (pid < 0 && errno == ECHILD)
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
        free(job);
    }
}

ssize_t read_shell_line(struct shell *shell, char **buffer, size_t *capacity)
{
    size_t length = 0;
    while (1) {
        reap_jobs(shell);
        fd_set fd;
        FD_ZERO(&fd);
        FD_SET(STDIN_FILENO, &fd);
        if (pselect(STDIN_FILENO + 1, &fd, NULL, NULL, NULL, &shell->input_mask) < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }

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
