#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define SHELL_COMMAND(name) extern const struct shell_command cmd_##name;
#include "command_registry.h"
#undef SHELL_COMMAND

static const struct shell_command *const commands[] = {
#define SHELL_COMMAND(name) &cmd_##name,
#include "command_registry.h"
#undef SHELL_COMMAND
    NULL
};

const struct shell_command *find_command(const char *name)
{
    for (size_t i = 0; commands[i]; ++i)
        if (strcmp(name, commands[i]->name) == 0)
            return commands[i];
    return NULL;
}

int run_child(struct shell *shell, int argc, char **argv)
{
    const struct shell_command *command = find_command(argv[0]);
    if (command)
        return command->run(shell, argc, argv);

    execvp(argv[0], argv);
    int error = errno;
    fprintf(stderr, "simplesh: %s: %s\n", argv[0], strerror(error));
    return error == ENOENT ? 127 : 126;
}
