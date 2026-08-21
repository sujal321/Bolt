/* Command parsing and human-readable output for BOLT. */

#include "bolt/commands.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "bolt/fs.h"
#include "bolt/util.h"

static void print_init_help(FILE *stream)
{
    (void)fprintf(stream,
                  "Usage: bolt init <project-name> [options]\n\n"
                  "Options:\n"
                  "  --language <generic|c|python|node|go|rust>  Select a language profile.\n"
                  "  --model <cli|library|service>                Select a project archetype.\n"
                  "  --force                                      Add to an existing directory safely.\n"
                  "  --list-languages | --list-models             Show supported profile names.\n\n"
                  "Defaults: --language generic --model cli. Existing files are never overwritten.\n");
}

static void print_clean_help(FILE *stream)
{
    (void)fprintf(stream,
                  "Usage: bolt clean <directory> [--apply]\n\n"
                  "Finds common language caches (Node, Python, Rust), .DS_Store, and temp files.\n"
                  "It is a dry run unless --apply is supplied.\n"
                  "Symbolic links are never followed or deleted.\n");
}

int command_init(int argc, char *argv[])
{
    const char *project_name;
    struct scaffold_options options = {
        SCAFFOLD_LANGUAGE_GENERIC,
        SCAFFOLD_MODEL_CLI,
        false
    };
    int index;

    if ((argc == 1) && ((strcmp(argv[0], "--help") == 0) ||
                        (strcmp(argv[0], "-h") == 0))) {
        print_init_help(stdout);
        return 0;
    }

    if ((argc == 1) && (strcmp(argv[0], "--list-languages") == 0)) {
        (void)puts("generic\nc\npython\nnode\ngo\nrust");
        return 0;
    }

    if ((argc == 1) && (strcmp(argv[0], "--list-models") == 0)) {
        (void)puts("cli\nlibrary\nservice");
        return 0;
    }

    if (argc < 1) {
        print_init_help(stderr);
        return 64;
    }

    project_name = argv[0];
    if (!fs_is_valid_project_name(project_name)) {
        (void)fprintf(stderr,
                      "bolt: invalid project name '%s' (use letters, digits, '.', '_' or '-')\n",
                      project_name);
        return 64;
    }

    for (index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--force") == 0) {
            options.force = true;
            continue;
        }

        if (strcmp(argv[index], "--language") == 0) {
            if ((index + 1 >= argc) || !fs_parse_language(argv[++index], &options.language)) {
                (void)fputs("bolt: init: --language needs generic, c, python, node, go, or rust\n", stderr);
                return 64;
            }
            continue;
        }

        if (strcmp(argv[index], "--model") == 0) {
            if ((index + 1 >= argc) || !fs_parse_model(argv[++index], &options.model)) {
                (void)fputs("bolt: init: --model needs cli, library, or service\n", stderr);
                return 64;
            }
            continue;
        }

        (void)fprintf(stderr, "bolt: init: unknown option '%s'\n", argv[index]);
        print_init_help(stderr);
        return 64;
    }

    if (fs_create_scaffold(project_name, project_name, &options) != 0) {
        log_errno("could not create project scaffold");
        return 1;
    }

    (void)printf("Created %s %s scaffold: %s\n", fs_language_name(options.language),
                 fs_model_name(options.model), project_name);
    return 0;
}

int command_clean(int argc, char *argv[])
{
    const char *directory;
    bool apply = false;
    struct clean_stats stats = {0U, 0U, 0U, 0U};

    if ((argc == 1) && ((strcmp(argv[0], "--help") == 0) ||
                        (strcmp(argv[0], "-h") == 0))) {
        print_clean_help(stdout);
        return 0;
    }

    if ((argc < 1) || (argc > 2)) {
        print_clean_help(stderr);
        return 64;
    }

    directory = argv[0];
    if (argc == 2) {
        if (strcmp(argv[1], "--apply") != 0) {
            (void)fprintf(stderr, "bolt: clean: unknown option '%s'\n", argv[1]);
            print_clean_help(stderr);
            return 64;
        }
        apply = true;
    }

    if (fs_clean_tree(directory, apply, &stats) != 0) {
        log_errno("could not inspect directory");
        return 1;
    }

    if (apply) {
        (void)printf("Removed %zu target%s", stats.removed,
                     (stats.removed == 1U) ? "" : "s");
    } else {
        (void)printf("Dry run: found %zu target%s", stats.candidates,
                     (stats.candidates == 1U) ? "" : "s");
    }
    (void)printf("; skipped %zu symlink%s; %zu error%s.\n",
                 stats.skipped_symlinks,
                 (stats.skipped_symlinks == 1U) ? "" : "s",
                 stats.errors,
                 (stats.errors == 1U) ? "" : "s");

    if (!apply && (stats.candidates > 0U)) {
        (void)puts("Nothing was deleted. Re-run with --apply to remove these targets.");
    }

    return (stats.errors == 0U) ? 0 : 1;
}
