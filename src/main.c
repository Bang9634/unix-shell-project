#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    struct shell shell = { .interactive = isatty(STDIN_FILENO) };
    char *input = NULL;
    size_t capacity = 0;

    if (shell_init(&shell) < 0) {
        perror("simplesh: initialize");
        return 1;
    }
    while (!shell.exit_requested) {
        if (shell.interactive) {
            fputs("shell> ", stdout);
            fflush(stdout);
        }
        if (read_shell_line(&shell, &input, &capacity) < 0) {
            if (errno == EINTR) {
                fputc('\n', stdout);
                shell.last_status = 130;
                continue;
            }
            if (errno) {
                perror("simplesh: read");
                shell.last_status = 1;
            }
            break;
        }

        struct command_line line = {0};
        const char *error = tokenize(input, &line);
        if (error) {
            fprintf(stderr, "simplesh: %s\n", error);
            shell.last_status = 2;
        } else {
            shell.last_status = run_line(&shell, &line);
        }
        free_command_line(&line);
    }
    shell_cleanup(&shell);
    free(input);
    return shell.last_status;
}
