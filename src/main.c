#include "shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    struct shell shell = { .interactive = isatty(STDIN_FILENO) };
    char *input = NULL;
    size_t capacity = 0;

    /* Leave unread script input available to commands that read stdin. */
    setvbuf(stdin, NULL, _IONBF, 0);
    while (!shell.exit_requested) {
        if (shell.interactive) {
            fputs("shell> ", stdout);
            fflush(stdout);
        }
        if (getline(&input, &capacity, stdin) < 0) {
            if (ferror(stdin)) {
                perror("simplesh: getline");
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
    free(input);
    return shell.last_status;
}
