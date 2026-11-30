#include "shell.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int rm_error(const char *path)
{
    fprintf(stderr, "rm: %s: %s\n", path, strerror(errno));
    return 1;
}

static int rm_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int opt;
    while ((opt = getopt(argc, argv, "")) != -1)
        return 2;
    if (optind == argc) {
        fprintf(stderr, "usage: rm PATH ...\n");
        return 2;
    }
    int status = 0;
    for (int i = optind; i < argc; ++i) {
        if (unlink(argv[i]) < 0)
            status |= rm_error(argv[i]);
    }
    return status;
}

const struct shell_command cmd_rm = { "rm", rm_command, 0 };
