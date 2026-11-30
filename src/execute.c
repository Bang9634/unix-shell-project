#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static int run_command(struct shell *shell, int argc, char **argv)
{
    const struct shell_command *command = find_command(argv[0]);
    if (command && command->in_parent)
        return command->run(shell, argc, argv);

    pid_t pid = fork();
    if (pid < 0) {
        perror("simplesh: fork");
        return 1;
    }
    if (pid == 0) {
        int status = run_child(shell, argc, argv);
        if (fflush(stdout) == EOF && status == 0)
            status = 1;
        _exit(status);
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

    char **argv = calloc(line->count + 1, sizeof(*argv));
    if (!argv) {
        perror("simplesh: calloc");
        return 1;
    }

    int status = 2;
    for (size_t i = 0; i < line->count; ++i) {
        if (line->tokens[i].kind != WORD) {
            fprintf(stderr, "simplesh: unexpected operator\n");
            goto done;
        }
        argv[i] = line->tokens[i].word;
    }
    status = run_command(shell, (int)line->count, argv);

done:
    free(argv);
    return status;
}
