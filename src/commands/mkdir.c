#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int create_directory(const char *path, mode_t mode, int existing_ok, int change_mode)
{
    if (mkdir(path, mode) == 0)
        return change_mode ? chmod(path, mode) : 0;

    if (existing_ok && errno == EEXIST) {
        struct stat st;
        if (stat(path, &st) == 0) {
            if (S_ISDIR(st.st_mode))
                return 0;
            errno = EEXIST;
        }
    }
    return -1;
}

static int create_parents(const char *operand, mode_t parent_mode, mode_t mode, int change_mode)
{
    char *path = strdup(operand);
    if (!path)
        return -1;
    size_t length = strlen(path);
    while (length > 1 && path[length - 1] == '/')
        path[--length] = '\0';

    int result = 0;
    for (size_t i = 1; i < length; ++i) {
        if (path[i] == '/' && path[i - 1] != '/') {
            path[i] = '\0';
            result = create_directory(path, parent_mode, 1, 0);
            path[i] = '/';
            if (result < 0)
                break;
        }
    }
    if (result == 0)
        result = create_directory(path, mode, 1, change_mode);
    int error = errno;
    free(path);
    errno = error;
    return result;
}

static int mkdir_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int parents = 0;
    int change_mode = 0;
    mode_t mode = 0777;
    int opt;
    while ((opt = getopt(argc, argv, "pm:")) != -1) {
        if (opt == 'p') {
            parents = 1;
        } else if (opt == 'm') {
            unsigned value = 0;
            const char *digit = optarg;
            while (*digit >= '0' && *digit <= '7' && value <= 07777)
                value = value * 8 + (unsigned)(*digit++ - '0');
            if (digit == optarg || *digit || value > 07777) {
                fprintf(stderr, "mkdir: invalid octal mode: %s\n", optarg);
                return 2;
            }
            mode = (mode_t)value;
            change_mode = 1;
        } else {
            return 2;
        }
    }
    if (optind == argc) {
        fprintf(stderr, "usage: mkdir [-p] [-m MODE] DIRECTORY ...\n");
        return 2;
    }

    mode_t mask = umask(0);
    umask(mask);
    mode_t parent_mode = (0777 & ~mask) | S_IWUSR | S_IXUSR;

    int status = 0;
    for (int i = optind; i < argc; ++i) {
        int result;
        if (parents) {
            /* The explicit parent mode already includes the user write/search bits. */
            umask(0);
            result = create_parents(argv[i], parent_mode, change_mode ? mode : (0777 & ~mask),
                                    change_mode);
            umask(mask);
        } else {
            result = create_directory(argv[i], mode, 0, change_mode);
        }
        if (result < 0) {
            fprintf(stderr, "mkdir: %s: %s\n", argv[i], strerror(errno));
            status = 1;
        }
    }
    return status;
}

const struct shell_command cmd_mkdir = { "mkdir", mkdir_command, 0 };
