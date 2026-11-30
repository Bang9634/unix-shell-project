#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int ln_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int symbolic = 0;
    int opt;
    while ((opt = getopt(argc, argv, "s")) != -1) {
        if (opt != 's')
            return 2;
        symbolic = 1;
    }
    if (argc - optind != 2) {
        fprintf(stderr, "usage: ln [-s] SOURCE DESTINATION\n");
        return 2;
    }
    const char *source = argv[optind];
    const char *target = argv[optind + 1];
    int result = symbolic ? symlink(source, target)
                          : linkat(AT_FDCWD, source, AT_FDCWD, target, 0);
    if (result < 0) {
        fprintf(stderr, "ln: %s -> %s: %s\n", target, source, strerror(errno));
        return 1;
    }
    return 0;
}

const struct shell_command cmd_ln = { "ln", ln_command, 0 };
