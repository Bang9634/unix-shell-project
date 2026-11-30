#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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

static int copy_file(const char *source, const char *destination)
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
    int opt;
    while ((opt = getopt(argc, argv, "")) != -1)
        return 2;
    if (argc - optind != 2) {
        fprintf(stderr, "usage: cp SOURCE DESTINATION\n");
        return 2;
    }
    const char *source = argv[optind];
    const char *destination = argv[optind + 1];
    if (copy_file(source, destination) < 0) {
        fprintf(stderr, "cp: %s -> %s: %s\n", source, destination, strerror(errno));
        return 1;
    }
    return 0;
}

const struct shell_command cmd_cp = { "cp", cp_command, 0 };
