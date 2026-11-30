#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int rmdir_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int opt;
    while ((opt = getopt(argc, argv, "")) != -1)
        return 2;
    if (argc - optind != 1) {
        fprintf(stderr, "usage: rmdir DIRECTORY\n");
        return 2;
    }
    if (rmdir(argv[optind]) < 0) {
        fprintf(stderr, "rmdir: %s: %s\n", argv[optind], strerror(errno));
        return 1;
    }
    return 0;
}

const struct shell_command cmd_rmdir = { "rmdir", rmdir_command, 0 };
