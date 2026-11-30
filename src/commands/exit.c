#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

static int exit_command(struct shell *shell, int argc, char **argv)
{
    if (argc > 2) {
        fprintf(stderr, "exit: expected at most one status\n");
        return 2;
    }

    int status = shell->last_status;
    if (argc == 2) {
        char *end;
        errno = 0;
        long value = strtol(argv[1], &end, 10);
        if (errno == ERANGE || end == argv[1] || *end) {
            fprintf(stderr, "exit: invalid status: %s\n", argv[1]);
            return 2;
        }
        status = (unsigned char)value;
    }
    shell->exit_requested = 1;
    return status;
}

const struct shell_command cmd_exit = { "exit", exit_command, 1 };
