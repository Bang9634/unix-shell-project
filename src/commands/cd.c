#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int cd_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    int operand = 1;
    if (operand < argc && strcmp(argv[operand], "-P") == 0)
        ++operand;
    if (operand < argc && strcmp(argv[operand], "--") == 0)
        ++operand;
    if (argc - operand > 1) {
        fprintf(stderr, "usage: cd [-P] [DIRECTORY | -]\n");
        return 2;
    }

    int print_path = operand < argc && strcmp(argv[operand], "-") == 0;
    const char *variable = print_path ? "OLDPWD" : "HOME";
    const char *path = operand == argc || print_path ? getenv(variable) : argv[operand];
    if (!path || ((operand == argc || print_path) && !*path)) {
        fprintf(stderr, "cd: %s is unset or empty\n", variable);
        return 1;
    }

    char *previous = current_directory();
    if (chdir(path) < 0) {
        fprintf(stderr, "cd: %s: %s\n", path, strerror(errno));
        free(previous);
        return 1;
    }

    char *current = current_directory();
    int result = 0;
    if ((previous ? setenv("OLDPWD", previous, 1) : unsetenv("OLDPWD")) < 0) {
        perror("cd: OLDPWD");
        result = 1;
    }
    if ((current ? setenv("PWD", current, 1) : unsetenv("PWD")) < 0) {
        perror("cd: PWD");
        result = 1;
    }
    if (print_path && (!current || puts(current) == EOF))
        result = 1;
    free(current);
    free(previous);
    return result;
}

const struct shell_command cmd_cd = { "cd", cd_command, 1 };
