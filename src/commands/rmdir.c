#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int remove_directory(char *path, int parents)
{
    size_t length = strlen(path);
    while (length > 1 && path[length - 1] == '/')
        path[--length] = '\0';

    for (;;) {
        if (rmdir(path) < 0)
            return -1;
        if (!parents)
            return 0;

        char *slash = strrchr(path, '/');
        if (!slash)
            return 0;
        while (slash > path && slash[-1] == '/')
            --slash;
        if (slash == path)
            return 0;
        *slash = '\0';
    }
}

static int rmdir_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int parents = 0;
    int opt;
    while ((opt = getopt(argc, argv, "p")) != -1) {
        if (opt != 'p')
            return 2;
        parents = 1;
    }
    if (optind == argc) {
        fprintf(stderr, "usage: rmdir [-p] DIRECTORY ...\n");
        return 2;
    }

    int status = 0;
    for (int i = optind; i < argc; ++i) {
        char *path = strdup(argv[i]);
        if (!path) {
            perror("rmdir: strdup");
            return 1;
        }
        if (remove_directory(path, parents) < 0) {
            fprintf(stderr, "rmdir: %s: %s\n", path, strerror(errno));
            status = 1;
        }
        free(path);
    }
    return status;
}

const struct shell_command cmd_rmdir = { "rmdir", rmdir_command, 0 };
