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

static int same_file(const struct stat *a, const struct stat *b)
{
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino;
}

static int remove_entry(int parent, const char *name, const char *path,
                        int recursive, int force, const struct stat *root)
{
    struct stat entry;
    if (fstatat(parent, name, &entry, AT_SYMLINK_NOFOLLOW) < 0)
        return force && errno == ENOENT ? 0 : rm_error(path);
    if (!S_ISDIR(entry.st_mode) || !recursive) {
        if (unlinkat(parent, name, 0) < 0 && !(force && errno == ENOENT))
            return rm_error(path);
        return 0;
    }

    int fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return force && errno == ENOENT ? 0 : rm_error(path);

    struct stat opened;
    if (fstat(fd, &opened) < 0) {
        int status = rm_error(path);
        close(fd);
        return status;
    }
    if (!same_file(&opened, &entry) || same_file(&opened, root)) {
        fprintf(stderr, "rm: cannot recursively remove %s\n", path);
        close(fd);
        return 1;
    }
    DIR *directory = fdopendir(fd);
    if (!directory) {
        int status = rm_error(path);
        close(fd);
        return status;
    }

    int status = 0;
    for (;;) {
        errno = 0;
        struct dirent *child = readdir(directory);
        if (!child) {
            if (errno)
                status |= rm_error(path);
            break;
        }
        if (strcmp(child->d_name, ".") == 0 || strcmp(child->d_name, "..") == 0)
            continue;
        size_t size = strlen(path) + strlen(child->d_name) + 2;
        char *child_path = malloc(size);
        if (!child_path) {
            status |= rm_error(path);
            break;
        }
        snprintf(child_path, size, "%s/%s", path, child->d_name);
        status |= remove_entry(fd, child->d_name, child_path, recursive, force, root);
        free(child_path);
    }
    if (closedir(directory) < 0)
        status |= rm_error(path);
    if (status)
        return status;

    if (fstatat(parent, name, &entry, AT_SYMLINK_NOFOLLOW) < 0)
        return force && errno == ENOENT ? 0 : rm_error(path);
    if (!same_file(&opened, &entry)) {
        fprintf(stderr, "rm: directory changed during removal: %s\n", path);
        return 1;
    }
    if (unlinkat(parent, name, AT_REMOVEDIR) < 0 && !(force && errno == ENOENT))
        return rm_error(path);
    return 0;
}

static int rm_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int force = 0;
    int recursive = 0;
    int opt;
    while ((opt = getopt(argc, argv, "frR")) != -1) {
        switch (opt) {
        case 'f': force = 1; break;
        case 'r':
        case 'R': recursive = 1; break;
        default: return 2;
        }
    }
    if (optind == argc) {
        if (force)
            return 0;
        fprintf(stderr, "usage: rm [-frR] PATH ...\n");
        return 2;
    }

    struct stat root;
    if (recursive && stat("/", &root) < 0)
        return rm_error("/");

    int status = 0;
    for (int i = optind; i < argc; ++i) {
        char *path = strdup(argv[i]);
        if (!path)
            return rm_error(argv[i]);
        size_t size = strlen(path);
        while (size > 1 && path[size - 1] == '/')
            path[--size] = '\0';
        const char *leaf = strrchr(path, '/');
        leaf = leaf ? leaf + 1 : path;
        if (strcmp(leaf, ".") == 0 || strcmp(leaf, "..") == 0) {
            fprintf(stderr, "rm: cannot remove %s\n", path);
            status = 1;
        } else {
            status |= remove_entry(AT_FDCWD, path, path, recursive, force, &root);
        }
        free(path);
    }
    return status;
}

const struct shell_command cmd_rm = { "rm", rm_command, 0 };
