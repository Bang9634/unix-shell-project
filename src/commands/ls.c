#include "shell.h"

#include <dirent.h>
#include <errno.h>
#include <grp.h>
#include <inttypes.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void mode_string(mode_t mode, char text[11])
{
    text[0] = S_ISDIR(mode) ? 'd' : S_ISLNK(mode) ? 'l' : S_ISFIFO(mode) ? 'p' :
              S_ISCHR(mode) ? 'c' : S_ISBLK(mode) ? 'b' : S_ISSOCK(mode) ? 's' : '-';
    const mode_t bits[] = {
        S_IRUSR, S_IWUSR, S_IXUSR, S_IRGRP, S_IWGRP, S_IXGRP, S_IROTH, S_IWOTH, S_IXOTH
    };
    for (size_t i = 0; i < sizeof(bits) / sizeof(*bits); ++i)
        text[i + 1] = mode & bits[i] ? "rwx"[i % 3] : '-';
    if (mode & S_ISUID)
        text[3] = mode & S_IXUSR ? 's' : 'S';
    if (mode & S_ISGID)
        text[6] = mode & S_IXGRP ? 's' : 'S';
    if (mode & S_ISVTX)
        text[9] = mode & S_IXOTH ? 't' : 'T';
    text[10] = '\0';
}

static char *link_target(const char *path)
{
    size_t capacity = 256;
    while (capacity <= (size_t)SSIZE_MAX) {
        char *text = malloc(capacity);
        if (!text)
            return NULL;
        ssize_t size = readlink(path, text, capacity);
        if (size >= 0 && (size_t)size < capacity) {
            text[size] = '\0';
            return text;
        }
        int error = errno;
        free(text);
        if (size < 0) {
            errno = error;
            return NULL;
        }
        capacity *= 2;
    }
    errno = ENAMETOOLONG;
    return NULL;
}

static int ls_error(const char *path)
{
    fprintf(stderr, "ls: %s: %s\n", path, strerror(errno));
    return 1;
}

static int output_entry(const char *name, const char *path, const struct stat *st, int details)
{
    if (!details) {
        puts(name);
        return 0;
    }

    char mode[11];
    char time_text[32] = "?";
    char user[32];
    char group[32];
    struct tm modified;
    mode_string(st->st_mode, mode);
    if (localtime_r(&st->st_mtime, &modified))
        strftime(time_text, sizeof(time_text), "%Y-%m-%d %H:%M", &modified);
    const struct passwd *owner = getpwuid(st->st_uid);
    const struct group *owner_group = getgrgid(st->st_gid);
    snprintf(user, sizeof(user), "%ju", (uintmax_t)st->st_uid);
    snprintf(group, sizeof(group), "%ju", (uintmax_t)st->st_gid);

    char *target = NULL;
    if (S_ISLNK(st->st_mode)) {
        target = link_target(path);
        if (!target)
            return ls_error(path);
    }
    printf("%s %ju %s %s %jd %s %s", mode, (uintmax_t)st->st_nlink,
           owner ? owner->pw_name : user, owner_group ? owner_group->gr_name : group,
           (intmax_t)st->st_size, time_text, name);
    if (target)
        printf(" -> %s", target);
    putchar('\n');
    free(target);
    return 0;
}

static int visible_entry(const struct dirent *entry)
{
    return entry->d_name[0] != '.';
}

static int list_directory(const char *path, int all, int details)
{
    struct dirent **entries;
    int count = scandir(path, &entries, all ? NULL : visible_entry, alphasort);
    if (count < 0)
        return ls_error(path);

    int status = 0;
    for (int i = 0; i < count; ++i) {
        const char *name = entries[i]->d_name;
        if (details) {
            size_t size = strlen(path) + strlen(name) + 2;
            char *joined = malloc(size);
            if (!joined) {
                status |= ls_error(path);
            } else {
                snprintf(joined, size, "%s/%s", path, name);
                struct stat st;
                status |= lstat(joined, &st) < 0 ? ls_error(joined)
                                                 : output_entry(name, joined, &st, 1);
                free(joined);
            }
        } else {
            puts(name);
        }
        free(entries[i]);
    }
    free(entries);
    return status;
}

static int ls_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int all = 0;
    int details = 0;
    int directory_itself = 0;
    int opt;
    while ((opt = getopt(argc, argv, "a1ld")) != -1) {
        switch (opt) {
        case 'a': all = 1; break;
        case '1': details = 0; break;
        case 'l': details = 1; break;
        case 'd': directory_itself = 1; break;
        default:
            fprintf(stderr, "usage: ls [-a1ld] [PATH ...]\n");
            return 2;
        }
    }

    int status = 0;
    int heading = 0;
    int count = argc - optind;
    for (int i = 0; i < (count ? count : 1); ++i) {
        const char *path = count ? argv[optind + i] : ".";
        struct stat st;
        if (lstat(path, &st) < 0) {
            status |= ls_error(path);
            continue;
        }

        int list = S_ISDIR(st.st_mode);
        if (!details && !directory_itself && S_ISLNK(st.st_mode)) {
            struct stat target;
            list = stat(path, &target) == 0 && S_ISDIR(target.st_mode);
        }
        if (!directory_itself && list) {
            if (count > 1) {
                if (heading)
                    putchar('\n');
                printf("%s:\n", path);
            }
            status |= list_directory(path, all, details);
        } else {
            status |= output_entry(path, path, &st, details);
        }
        heading = 1;
    }
    return status;
}

const struct shell_command cmd_ls = { "ls", ls_command, 0 };
