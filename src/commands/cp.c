#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *copy_destination(const char *directory, const char *source)
{
    const char *name = strrchr(source, '/');
    name = name ? name + 1 : source;
    if (!*name) {
        errno = EISDIR;
        return NULL;
    }
    size_t size = strlen(directory) + strlen(name) + 2;
    char *path = malloc(size);
    if (path)
        snprintf(path, size, "%s/%s", directory, name);
    return path;
}

static int copy_data(int input, int output)
{
    char buffer[16384];
    for (;;) {
        ssize_t size = read(input, buffer, sizeof(buffer));
        if (size < 0 && errno == EINTR)
            continue;
        if (size <= 0)
            return size == 0 ? 0 : -1;
        for (ssize_t written = 0; written < size;) {
            ssize_t result = write(output, buffer + written, (size_t)(size - written));
            if (result < 0 && errno == EINTR)
                continue;
            if (result <= 0) {
                if (result == 0)
                    errno = EIO;
                return -1;
            }
            written += result;
        }
    }
}

static int copy_file(const char *source, const char *destination, int preserve)
{
    int input = open(source, O_RDONLY | O_NONBLOCK);
    int output = -1;
    struct stat from;
    struct stat to;
    if (input < 0 || fstat(input, &from) < 0)
        goto failure;
    if (!S_ISREG(from.st_mode)) {
        errno = S_ISDIR(from.st_mode) ? EISDIR : EINVAL;
        goto failure;
    }

    output = open(destination, O_WRONLY | O_CREAT | O_NONBLOCK, from.st_mode & 0777);
    if (output < 0 || fstat(output, &to) < 0)
        goto failure;
    if (!S_ISREG(to.st_mode) || (from.st_dev == to.st_dev && from.st_ino == to.st_ino)) {
        errno = EINVAL;
        goto failure;
    }
    if (ftruncate(output, 0) < 0 || copy_data(input, output) < 0)
        goto failure;
    if (preserve) {
        struct timespec times[2] = { from.st_atim, from.st_mtim };
        if (fchmod(output, from.st_mode & 0777) < 0 || futimens(output, times) < 0)
            goto failure;
    }
    close(input);
    return close(output);

failure:
    {
        int error = errno;
        if (input >= 0)
            close(input);
        if (output >= 0)
            close(output);
        errno = error;
        return -1;
    }
}

static int cp_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int preserve = 0;
    int opt;
    while ((opt = getopt(argc, argv, "p")) != -1) {
        if (opt != 'p')
            return 2;
        preserve = 1;
    }

    int operands = argc - optind;
    if (operands < 2) {
        fprintf(stderr, "usage: cp [-p] SOURCE ... DESTINATION\n");
        return 2;
    }

    const char *destination = argv[argc - 1];
    struct stat st;
    int directory = stat(destination, &st) == 0 && S_ISDIR(st.st_mode);
    if (operands > 2 && !directory) {
        fprintf(stderr, "cp: %s: target must be a directory\n", destination);
        return 1;
    }

    int status = 0;
    for (int i = optind; i < argc - 1; ++i) {
        char *target = directory ? copy_destination(destination, argv[i]) : NULL;
        if (directory && !target) {
            fprintf(stderr, "cp: %s: %s\n", argv[i], strerror(errno));
            status = 1;
            continue;
        }
        const char *path = target ? target : destination;
        if (copy_file(argv[i], path, preserve) < 0) {
            fprintf(stderr, "cp: %s -> %s: %s\n", argv[i], path, strerror(errno));
            status = 1;
        }
        free(target);
    }
    return status;
}

const struct shell_command cmd_cp = { "cp", cp_command, 0 };
