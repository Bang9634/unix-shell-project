#include "shell.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

char *current_directory(void)
{
    for (size_t size = 256; size <= SIZE_MAX / 2; size *= 2) {
        char *path = malloc(size);
        if (!path)
            return NULL;
        if (getcwd(path, size))
            return path;
        int error = errno;
        free(path);
        if (error != ERANGE) {
            errno = error;
            return NULL;
        }
    }
    errno = ENAMETOOLONG;
    return NULL;
}
