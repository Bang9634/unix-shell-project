#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

struct numbering {
    uintmax_t line;
    int at_start;
};

static int cat_input(int fd, const char *name, struct numbering *numbering)
{
    char buffer[16384];
    for (;;) {
        ssize_t size = read(fd, buffer, sizeof(buffer));
        if (size < 0) {
            if (errno == EINTR)
                continue;
            fprintf(stderr, "cat: %s: %s\n", name, strerror(errno));
            return 1;
        }
        if (size == 0)
            return 0;

        if (numbering) {
            size_t offset = 0;
            while (offset < (size_t)size) {
                if (numbering->at_start && printf("%6ju\t", numbering->line++) < 0)
                    return -1;
                const char *start = buffer + offset;
                const char *newline = memchr(start, '\n', (size_t)size - offset);
                size_t length = newline ? (size_t)(newline - start) + 1 : (size_t)size - offset;
                if (fwrite(start, 1, length, stdout) != length)
                    return -1;
                numbering->at_start = newline != NULL;
                offset += length;
            }
        } else if (fwrite(buffer, 1, (size_t)size, stdout) != (size_t)size) {
            return -1;
        }
        if (fflush(stdout) == EOF)
            return -1;
    }
}

static int cat_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    struct numbering numbering = { .line = 1, .at_start = 1 };
    struct numbering *prefix = NULL;
    int opt;
    while ((opt = getopt(argc, argv, "n")) != -1) {
        if (opt != 'n')
            return 2;
        prefix = &numbering;
    }

    int count = argc - optind;
    int status = 0;
    for (int i = 0; i < (count ? count : 1); ++i) {
        const char *path = count ? argv[optind + i] : "-";
        int from_stdin = strcmp(path, "-") == 0;
        int fd = from_stdin ? STDIN_FILENO : open(path, O_RDONLY);
        if (fd < 0) {
            fprintf(stderr, "cat: %s: %s\n", path, strerror(errno));
            status = 1;
            continue;
        }
        int result = cat_input(fd, from_stdin ? "(standard input)" : path, prefix);
        int error = errno;
        if (!from_stdin)
            close(fd);
        if (result < 0) {
            fprintf(stderr, "cat: stdout: %s\n", strerror(error));
            return 1;
        }
        status |= result;
    }
    return status;
}

const struct shell_command cmd_cat = { "cat", cat_command, 0 };
