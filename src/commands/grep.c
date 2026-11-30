#include "shell.h"

#include <errno.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

struct search {
    const char *pattern;
    size_t length;
    regex_t regex;
    int fixed;
    int ignore_case;
    int invert;
    int numbers;
    int quiet;
};

static int fixed_match(const struct search *search, const char *line)
{
    if (!search->ignore_case)
        return strstr(line, search->pattern) != NULL;
    for (const char *candidate = line;; ++candidate) {
        if (strncasecmp(candidate, search->pattern, search->length) == 0)
            return 1;
        if (!*candidate)
            return 0;
    }
}

static void regex_error(const regex_t *regex, int code)
{
    char message[256];
    regerror(code, regex, message, sizeof(message));
    fprintf(stderr, "grep: %s\n", message);
}

static int search_file(const struct search *search, FILE *input, const char *name, int prefix)
{
    char *line = NULL;
    size_t capacity = 0;
    size_t number = 0;
    int status = 1;
    for (;;) {
        ssize_t size = getline(&line, &capacity, input);
        if (size < 0) {
            if (!feof(input)) {
                fprintf(stderr, "grep: %s: %s\n", name, strerror(errno));
                status = 2;
            }
            break;
        }

        ++number;
        int newline = size > 0 && line[size - 1] == '\n';
        if (newline)
            line[size - 1] = '\0';
        int matched;
        if (search->fixed) {
            matched = fixed_match(search, line);
        } else {
            int result = regexec(&search->regex, line, 0, NULL, 0);
            if (result != 0 && result != REG_NOMATCH) {
                regex_error(&search->regex, result);
                status = 2;
                break;
            }
            matched = result == 0;
        }

        if (matched == search->invert)
            continue;
        status = 0;
        if (search->quiet)
            break;
        if ((prefix && printf("%s:", name) < 0) ||
            (search->numbers && printf("%zu:", number) < 0) ||
            fwrite(line, 1, (size_t)size - newline, stdout) != (size_t)size - newline ||
            putchar('\n') == EOF) {
            perror("grep: stdout");
            status = 2;
            break;
        }
    }
    free(line);
    return status;
}

static int grep_command(struct shell *shell, int argc, char **argv)
{
    (void)shell;
    struct search search = {0};
    int extended = 0;
    int opt;
    while ((opt = getopt(argc, argv, "EFivnq")) != -1) {
        switch (opt) {
        case 'E': extended = 1; search.fixed = 0; break;
        case 'F': search.fixed = 1; break;
        case 'i': search.ignore_case = 1; break;
        case 'v': search.invert = 1; break;
        case 'n': search.numbers = 1; break;
        case 'q': search.quiet = 1; break;
        default: return 2;
        }
    }
    if (optind == argc) {
        fprintf(stderr, "usage: grep [-EFivnq] PATTERN [FILE ...]\n");
        return 2;
    }

    search.pattern = argv[optind++];
    search.length = strlen(search.pattern);
    if (!search.fixed) {
        int flags = REG_NOSUB;
        if (extended)
            flags |= REG_EXTENDED;
        if (search.ignore_case)
            flags |= REG_ICASE;
        int error = regcomp(&search.regex, search.pattern, flags);
        if (error) {
            regex_error(&search.regex, error);
            return 2;
        }
    }

    int count = argc - optind;
    int status = 1;
    for (int i = 0; i < (count ? count : 1); ++i) {
        const char *name = count ? argv[optind + i] : "-";
        int from_stdin = strcmp(name, "-") == 0;
        FILE *input = from_stdin ? stdin : fopen(name, "r");
        if (!input) {
            fprintf(stderr, "grep: %s: %s\n", name, strerror(errno));
            status = 2;
            continue;
        }
        int result = search_file(&search, input, from_stdin ? "(standard input)" : name, count > 1);
        if (!from_stdin)
            fclose(input);
        if (result == 0 && search.quiet) {
            status = 0;
            break;
        }
        if (result == 2 || (result == 0 && status == 1))
            status = result;
    }
    if (!search.fixed)
        regfree(&search.regex);
    if (!search.quiet && fflush(stdout) == EOF) {
        perror("grep: stdout");
        status = 2;
    }
    return status;
}

const struct shell_command cmd_grep = { "grep", grep_command, 0 };
