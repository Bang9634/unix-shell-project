#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *move_destination(const char *directory, const char *source)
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
    char *path = malloc(prefix + length + 2);
    if (path) {
        memcpy(path, directory, prefix);
        path[prefix] = '/';
        memcpy(path + prefix + 1, name, length);
        path[prefix + length + 1] = '\0';
    }
    return path;
}

static int mv_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    if (getopt(argc, argv, "") != -1)
        return 2;
    int operands = argc - optind;
    if (operands < 2) {
        fprintf(stderr, "usage: mv SOURCE ... DESTINATION\n");
        return 2;
    }

    const char *destination = argv[argc - 1];
    struct stat st;
    int directory = stat(destination, &st) == 0 && S_ISDIR(st.st_mode);
    if (operands > 2 && !directory) {
        fprintf(stderr, "mv: %s: target must be a directory\n", destination);
        return 1;
    }

    int status = 0;
    for (int i = optind; i < argc - 1; ++i) {
        char *allocated = directory ? move_destination(destination, argv[i]) : NULL;
        if (directory && !allocated) {
            fprintf(stderr, "mv: %s: %s\n", argv[i], strerror(errno));
            status = 1;
            continue;
        }
        const char *target = allocated ? allocated : destination;
        if (rename(argv[i], target) < 0) {
            fprintf(stderr, "mv: %s -> %s: %s\n", argv[i], target, strerror(errno));
            status = 1;
        }
        free(allocated);
    }
    return status;
}

const struct shell_command cmd_mv = { "mv", mv_command, 0 };
