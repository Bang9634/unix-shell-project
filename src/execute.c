#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static int run_command(struct shell *shell, int argc, char **argv, int background)
{
    const struct shell_command *command = find_command(argv[0]);
    if (!background && command && command->in_parent)
        return command->run(shell, argc, argv);

    struct job *job = background ? allocate_job() : NULL;
    if (background && !job) {
        perror("simplesh: malloc");
        return 1;
    }
    pid_t pid = fork();
    if (pid < 0) {
        perror("simplesh: fork");
        free(job);
        return 1;
    }
    if (pid == 0) {
        if ((background && setpgid(0, 0) < 0) || restore_child_mask(shell) < 0) {
            perror("simplesh: child setup");
            _exit(1);
        }
        if (background && !shell->interactive) {
            int fd = open("/dev/null", O_RDONLY);
            if (fd < 0 || dup2(fd, STDIN_FILENO) < 0) {
                perror("simplesh: /dev/null");
                _exit(1);
            }
            if (fd != STDIN_FILENO)
                close(fd);
        }
        int status = run_child(shell, argc, argv);
        if (fflush(stdout) == EOF && status == 0)
            status = 1;
        _exit(status);
    }
    if (background) {
        /* The child also sets its group before running the command. */
        (void)setpgid(pid, pid);
        remember_job(shell, job, pid, 1);
        if (shell->interactive)
            fprintf(stderr, "[%ld] started\n", (long)pid);
        return 0;
    }

    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            perror("simplesh: waitpid");
            return 1;
        }
    }
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1;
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
    char **argv = calloc(count + 1, sizeof(*argv));
    if (!argv) {
        perror("simplesh: calloc");
        return 1;
    }

    int status = 2;
    for (size_t i = 0; i < count; ++i) {
        if (line->tokens[i].kind != WORD) {
            fprintf(stderr, "simplesh: unexpected operator\n");
            goto done;
        }
        argv[i] = line->tokens[i].word;
    }
    status = run_command(shell, (int)count, argv, background);

done:
    free(argv);
    return status;
}
