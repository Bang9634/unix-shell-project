#include "shell.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static enum token_kind token_kind(char ch)
{
    switch (ch) {
    case '&': return AMPERSAND;
    case '<': return INPUT;
    case '>': return OUTPUT;
    case '|': return PIPE;
    default: return WORD;
    }
}

const char *tokenize(const char *input, struct command_line *line)
{
    size_t length = strlen(input);
    line->tokens = calloc(length + 1, sizeof(*line->tokens));
    line->storage = malloc(length + 1);
    if (!line->tokens || !line->storage)
        return "out of memory";

    char *out = line->storage;
    while (*input) {
        if (isspace((unsigned char)*input)) {
            ++input;
            continue;
        }
        if (*input == '#')
            break;

        struct token *token = &line->tokens[line->count++];
        token->kind = token_kind(*input);
        if (token->kind != WORD) {
            ++input;
            continue;
        }

        token->word = out;
        char quote = '\0';
        while (*input) {
            char ch = *input++;
            if (ch == quote) {
                quote = '\0';
            } else if (ch == '\\' && quote != '\'') {
                if (!*input || *input == '\n')
                    return "incomplete escape";
                if (quote == '"' && !strchr("\\\"$`", *input))
                    *out++ = ch;
                else
                    *out++ = *input++;
            } else if (quote) {
                if (ch == '\n')
                    return "unterminated quote";
                *out++ = ch;
            } else if (ch == '\'' || ch == '"') {
                quote = ch;
            } else if (isspace((unsigned char)ch) || token_kind(ch) != WORD) {
                --input;
                break;
            } else {
                *out++ = ch;
            }
        }
        if (quote)
            return "unterminated quote";
        *out++ = '\0';
    }
    return NULL;
}

void free_command_line(struct command_line *line)
{
    free(line->tokens);
    free(line->storage);
}
