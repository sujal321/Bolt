#ifndef BOLT_FS_H
#define BOLT_FS_H

#include <stdbool.h>
#include <stddef.h>

/* A summary lets the UI stay separate from the directory-walking code. */
struct clean_stats {
    size_t candidates;
    size_t removed;
    size_t skipped_symlinks;
    size_t errors;
};

/* Every scaffold is a language profile combined with a project archetype. */
enum scaffold_language {
    SCAFFOLD_LANGUAGE_GENERIC,
    SCAFFOLD_LANGUAGE_C,
    SCAFFOLD_LANGUAGE_PYTHON,
    SCAFFOLD_LANGUAGE_NODE,
    SCAFFOLD_LANGUAGE_GO,
    SCAFFOLD_LANGUAGE_RUST
};

enum scaffold_model {
    SCAFFOLD_MODEL_CLI,
    SCAFFOLD_MODEL_LIBRARY,
    SCAFFOLD_MODEL_SERVICE
};

struct scaffold_options {
    enum scaffold_language language;
    enum scaffold_model model;
    bool force;
};

/*
 * Recursively find removable entries beneath path. With apply=false it never
 * mutates the filesystem. The walker never follows symbolic links.
 */
int fs_clean_tree(const char *path, bool apply, struct clean_stats *stats);

/* Create a language/profile scaffold. --force is additive: it never overwrites. */
int fs_create_scaffold(const char *path, const char *project_name,
                       const struct scaffold_options *options);

/* Translate stable command-line names to the internal profile enums. */
bool fs_parse_language(const char *value, enum scaffold_language *language);
bool fs_parse_model(const char *value, enum scaffold_model *model);
const char *fs_language_name(enum scaffold_language language);
const char *fs_model_name(enum scaffold_model model);

/* Return true only for a project name that is safe to use as one directory. */
bool fs_is_valid_project_name(const char *name);

#endif /* BOLT_FS_H */
