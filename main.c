/*
 * BOLT -- Bootstrap, Organize, and Lighten Trees.
 *
 * main.c deliberately owns only process-level responsibilities: parse the
 * top-level command, call its implementation, and translate its result into
 * an exit status. Filesystem work lives in src/ so it stays testable.
 */

#include <stdio.h>
#include <string.h>

#include "bolt/commands.h"

static void print_usage(FILE *stream)
{
    (void)fprintf(stream,
                  "Usage:\n"
                  "  bolt init <project-name> [--language <profile>] [--model <archetype>] [--force]\n"
                  "  bolt clean <directory> [--apply]\n"
                  "\n"
                  "Commands:\n"
                  "  init   Create a modular project in C, Python, Node, Go, Rust, or generic.\n"
                  "  clean  Find known disposable files. Dry-run is the default.\n"
                  "\n"
                  "Run 'bolt <command> --help' for command-specific help.\n");
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        print_usage(stderr);
        return 64; /* EX_USAGE, without requiring a non-standard header. */
    }

    if (strcmp(argv[1], "init") == 0) {
        return command_init(argc - 2, argv + 2);
    }

    if (strcmp(argv[1], "clean") == 0) {
        return command_clean(argc - 2, argv + 2);
    }

    if ((strcmp(argv[1], "--help") == 0) || (strcmp(argv[1], "-h") == 0)) {
        print_usage(stdout);
        return 0;
    }

    (void)fprintf(stderr, "bolt: unknown command '%s'\n\n", argv[1]);
    print_usage(stderr);
    return 64;
}
