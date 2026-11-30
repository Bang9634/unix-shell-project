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
    int force = 0;
    int opt;
    while ((opt = getopt(argc, argv, "f")) != -1) {
        if (opt != 'f')
            return 2;
        force = 1;
    }
    if (optind == argc) {
        if (force)
            return 0;
        fprintf(stderr, "usage: rm [-f] PATH ...\n");
        return 2;
    }
    int status = 0;
    for (int i = optind; i < argc; ++i) {
        if (unlink(argv[i]) < 0 && !(force && errno == ENOENT))
            status |= rm_error(argv[i]);
    }
    return status;
}

const struct shell_command cmd_rm = { "rm", rm_command, 0 };
