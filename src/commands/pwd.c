#include "shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int pwd_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int opt;
    while ((opt = getopt(argc, argv, "P")) != -1)
        if (opt != 'P')
            return 2;
    if (optind != argc) {
        fprintf(stderr, "usage: pwd [-P]\n");
        return 2;
    }
    char *path = current_directory();
    if (!path) {
        perror("pwd");
        return 1;
    }
    int result = puts(path);
    free(path);
    return result == EOF ? 1 : 0;
}

const struct shell_command cmd_pwd = { "pwd", pwd_command, 0 };
