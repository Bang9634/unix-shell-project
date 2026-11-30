#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *link_in_directory(const char *directory, const char *source)
{
    const char *end = source + strlen(source);
    while (end > source && end[-1] == '/')
        --end;
    const char *name = end;
    while (name > source && name[-1] != '/')
        --name;
    if (name == end) {
        errno = EINVAL;
        return NULL;
    }

    size_t prefix = strlen(directory);
    size_t length = (size_t)(end - name);
    char *destination = malloc(prefix + length + 2);
    if (destination) {
        memcpy(destination, directory, prefix);
        destination[prefix] = '/';
        memcpy(destination + prefix + 1, name, length);
        destination[prefix + length + 1] = '\0';
    }
    return destination;
}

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

    int operands = argc - optind;
    if (operands < 1) {
        fprintf(stderr, "usage: ln [-s] SOURCE [DESTINATION]\n"
                        "       ln [-s] SOURCE ... DIRECTORY\n");
        return 2;
    }

    const char *destination = operands == 1 ? "." : argv[argc - 1];
    int sources_end = operands == 1 ? argc : argc - 1;
    struct stat st;
    int directory = stat(destination, &st) == 0 && S_ISDIR(st.st_mode);
    if (operands > 2 && !directory) {
        fprintf(stderr, "ln: %s: target must be a directory\n", destination);
        return 1;
    }

    int status = 0;
    for (int i = optind; i < sources_end; ++i) {
        const char *source = argv[i];
        char *allocated = directory ? link_in_directory(destination, source) : NULL;
        if (directory && !allocated) {
            fprintf(stderr, "ln: %s: %s\n", source, strerror(errno));
            status = 1;
            continue;
        }

        const char *target = allocated ? allocated : destination;
        int result = symbolic ? symlink(source, target)
                              : linkat(AT_FDCWD, source, AT_FDCWD, target, 0);
        if (result < 0) {
            fprintf(stderr, "ln: %s -> %s: %s\n", target, source, strerror(errno));
            status = 1;
        }
        free(allocated);
    }
    return status;
}

const struct shell_command cmd_ln = { "ln", ln_command, 0 };
