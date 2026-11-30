#ifndef SIMPLESH_SHELL_H
#define SIMPLESH_SHELL_H

#include <stddef.h>

struct shell {
    int interactive;
    int last_status;
    int exit_requested;
};

struct shell_command {
    const char *name;
    int (*run)(struct shell *shell, int argc, char **argv);
    int in_parent;
};

enum token_kind { WORD, AMPERSAND, INPUT, OUTPUT, PIPE };

struct token {
    enum token_kind kind;
    char *word;
};

struct command_line {
    struct token *tokens;
    size_t count;
    char *storage;
};

const char *tokenize(const char *input, struct command_line *line);
void free_command_line(struct command_line *line);
int run_line(struct shell *shell, const struct command_line *line);
const struct shell_command *find_command(const char *name);
int run_child(struct shell *shell, int argc, char **argv);

#endif
