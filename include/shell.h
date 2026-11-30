#ifndef SIMPLESH_SHELL_H
#define SIMPLESH_SHELL_H

#include <signal.h>
#include <stddef.h>
#include <sys/types.h>

struct job;

struct shell {
    int interactive;
    int last_status;
    int exit_requested;
    pid_t group;
    sigset_t original_mask;
    sigset_t input_mask;
    struct job *jobs;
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

struct redirection {
    enum token_kind kind;
    const char *path;
};

struct invocation {
    int argc;
    char **argv;
    struct redirection *redirects;
    size_t redirect_count;
};

int apply_redirections(const struct invocation *invocation);
int run_parent_command(struct shell *shell, const struct shell_command *command,
                       const struct invocation *invocation);
const char *tokenize(const char *input, struct command_line *line);
void free_command_line(struct command_line *line);
int shell_init(struct shell *shell);
void shell_cleanup(struct shell *shell);
void reap_jobs(struct shell *shell);
ssize_t read_shell_line(struct shell *shell, char **buffer, size_t *capacity);
struct job *allocate_job(void);
void remember_job(struct shell *shell, struct job *job, pid_t group, size_t remaining, int stopped);
int reset_child_signals(const struct shell *shell);
int run_line(struct shell *shell, const struct command_line *line);
char *current_directory(void);
const struct shell_command *find_command(const char *name);
int run_child(struct shell *shell, int argc, char **argv);

#endif
