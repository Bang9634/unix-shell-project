#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int target_fd(const struct redirection *redirect)
{
    return redirect->kind == INPUT ? STDIN_FILENO : STDOUT_FILENO;
}

int apply_redirections(const struct invocation *invocation)
{
    for (size_t i = 0; i < invocation->redirect_count; ++i) {
        const struct redirection *redirect = &invocation->redirects[i];
        int target = target_fd(redirect);
        int flags = target == STDIN_FILENO ? O_RDONLY : O_WRONLY | O_CREAT | O_TRUNC;
        int fd = open(redirect->path, flags, 0666);
        if (fd < 0) {
            fprintf(stderr, "simplesh: %s: %s\n", redirect->path, strerror(errno));
            return -1;
        }
        if (fd != target) {
            int result = dup2(fd, target);
            int error = errno;
            close(fd);
            if (result < 0) {
                fprintf(stderr, "simplesh: dup2: %s\n", strerror(error));
                return -1;
            }
        }
    }
    return 0;
}

int run_parent_command(struct shell *shell, const struct shell_command *command,
                       const struct invocation *invocation)
{
    if (invocation->redirect_count == 0) {
        int result = command->run(shell, invocation->argc, invocation->argv);
        if (fflush(stdout) == EOF && result == 0)
            result = 1;
        return result;
    }

    int saved[2] = { -1, -1 };
    int original_closed[2] = { 0, 0 };
    int status = 1;
    fflush(stdout);
    for (size_t i = 0; i < invocation->redirect_count; ++i) {
        int target = target_fd(&invocation->redirects[i]);
        if (saved[target] >= 0 || original_closed[target])
            continue;
        saved[target] = fcntl(target, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        if (saved[target] < 0) {
            if (errno != EBADF) {
                perror("simplesh: save redirection");
                goto restore;
            }
            original_closed[target] = 1;
        }
    }

    if (apply_redirections(invocation) == 0) {
        status = command->run(shell, invocation->argc, invocation->argv);
        if (fflush(stdout) == EOF && status == 0)
            status = 1;
    }

restore:
    for (int target = STDIN_FILENO; target <= STDOUT_FILENO; ++target) {
        if (saved[target] >= 0) {
            if (dup2(saved[target], target) < 0) {
                perror("simplesh: restore redirection");
                status = 1;
            }
            close(saved[target]);
        } else if (original_closed[target]) {
            close(target);
        }
    }
    clearerr(stdout);
    return status;
}
