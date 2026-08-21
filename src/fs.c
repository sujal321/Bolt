/*
 * Filesystem primitives.
 *
 * The cleaner is descriptor-relative (openat/fstatat/unlinkat). Combined with
 * O_NOFOLLOW and AT_SYMLINK_NOFOLLOW, this prevents accidental link traversal
 * and avoids changing the process working directory during recursion.
 */

#include "bolt/fs.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "bolt/util.h"

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#ifndef O_NOFOLLOW
#error "BOLT requires O_NOFOLLOW to preserve its symlink-safety guarantee"
#endif

enum { PATH_BUFFER_SIZE = 4096 };

static bool has_suffix(const char *value, const char *suffix)
{
    const size_t value_length = strlen(value);
    const size_t suffix_length = strlen(suffix);

    return (value_length >= suffix_length) &&
           (strcmp(value + value_length - suffix_length, suffix) == 0);
}

static bool is_cleanup_target(const char *name, const struct stat *entry)
{
    if (S_ISDIR(entry->st_mode)) {
        return (strcmp(name, "node_modules") == 0) ||
               (strcmp(name, ".cache") == 0) ||
               (strcmp(name, "__pycache__") == 0) ||
               (strcmp(name, ".pytest_cache") == 0) ||
               (strcmp(name, ".mypy_cache") == 0) ||
               (strcmp(name, ".ruff_cache") == 0) ||
               (strcmp(name, ".tox") == 0) ||
               (strcmp(name, ".nox") == 0) ||
               (strcmp(name, "target") == 0);
    }

    if (!S_ISREG(entry->st_mode)) {
        return false;
    }

    return (strcmp(name, ".DS_Store") == 0) ||
           (strcmp(name, "npm-debug.log") == 0) ||
           (strcmp(name, "yarn-error.log") == 0) ||
           has_suffix(name, ".tmp") ||
           has_suffix(name, ".pyc") ||
           has_suffix(name, ".pyo");
}

static int open_child_directory(int parent_fd, const char *name)
{
    return openat(parent_fd, name, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
}

/* Remove one directory's contents, then remove the directory from its parent. */
static int remove_directory_at(int parent_fd, const char *name, struct clean_stats *stats)
{
    DIR *directory;
    int child_fd = open_child_directory(parent_fd, name);

    if (child_fd < 0) {
        log_errno(name);
        stats->errors++;
        return -1;
    }

    directory = fdopendir(child_fd);
    if (directory == NULL) {
        log_errno(name);
        (void)close(child_fd);
        stats->errors++;
        return -1;
    }

    for (;;) {
        struct dirent *entry;
        struct stat child_info;

        errno = 0;
        entry = readdir(directory);
        if (entry == NULL) {
            if (errno != 0) {
                log_errno(name);
                stats->errors++;
            }
            break;
        }

        if ((strcmp(entry->d_name, ".") == 0) || (strcmp(entry->d_name, "..") == 0)) {
            continue;
        }

        if (fstatat(child_fd, entry->d_name, &child_info, AT_SYMLINK_NOFOLLOW) != 0) {
            log_errno(entry->d_name);
            stats->errors++;
            continue;
        }

        if (S_ISLNK(child_info.st_mode)) {
            /* A link is never followed or deleted, even inside a target tree. */
            stats->skipped_symlinks++;
            continue;
        }

        if (S_ISDIR(child_info.st_mode)) {
            (void)remove_directory_at(child_fd, entry->d_name, stats);
        } else if (unlinkat(child_fd, entry->d_name, 0) != 0) {
            log_errno(entry->d_name);
            stats->errors++;
        }
    }

    if (closedir(directory) != 0) {
        log_errno(name);
        stats->errors++;
        return -1;
    }

    if (unlinkat(parent_fd, name, AT_REMOVEDIR) != 0) {
        log_errno(name);
        stats->errors++;
        return -1;
    }

    return 0;
}

/* Walk an already-open directory. fdopendir takes ownership of directory_fd. */
static void walk_directory(int directory_fd, bool apply, struct clean_stats *stats)
{
    DIR *directory = fdopendir(directory_fd);

    if (directory == NULL) {
        log_errno("fdopendir");
        (void)close(directory_fd);
        stats->errors++;
        return;
    }

    for (;;) {
        struct dirent *entry;
        struct stat entry_info;

        errno = 0;
        entry = readdir(directory);
        if (entry == NULL) {
            if (errno != 0) {
                log_errno("readdir");
                stats->errors++;
            }
            break;
        }

        if ((strcmp(entry->d_name, ".") == 0) || (strcmp(entry->d_name, "..") == 0)) {
            continue;
        }

        if (fstatat(directory_fd, entry->d_name, &entry_info, AT_SYMLINK_NOFOLLOW) != 0) {
            log_errno(entry->d_name);
            stats->errors++;
            continue;
        }

        if (S_ISLNK(entry_info.st_mode)) {
            stats->skipped_symlinks++;
            continue;
        }

        if (is_cleanup_target(entry->d_name, &entry_info)) {
            int result = 0;

            stats->candidates++;
            (void)printf("%s: %s\n", apply ? "remove" : "would remove", entry->d_name);
            if (!apply) {
                continue;
            }

            if (S_ISDIR(entry_info.st_mode)) {
                result = remove_directory_at(directory_fd, entry->d_name, stats);
            } else {
                result = unlinkat(directory_fd, entry->d_name, 0);
                if (result != 0) {
                    log_errno(entry->d_name);
                    stats->errors++;
                }
            }
            if (result == 0) {
                stats->removed++;
            }
            continue;
        }

        if (S_ISDIR(entry_info.st_mode)) {
            const int child_fd = open_child_directory(directory_fd, entry->d_name);
            if (child_fd < 0) {
                log_errno(entry->d_name);
                stats->errors++;
                continue;
            }
            walk_directory(child_fd, apply, stats);
        }
    }

    if (closedir(directory) != 0) {
        log_errno("closedir");
        stats->errors++;
    }
}

int fs_clean_tree(const char *path, bool apply, struct clean_stats *stats)
{
    char resolved_path[PATH_BUFFER_SIZE];
    int root_fd;

    if ((path == NULL) || (stats == NULL)) {
        errno = EINVAL;
        return -1;
    }

    if (realpath(path, resolved_path) == NULL) {
        return -1;
    }

    /* Cleaning the filesystem root would make a typo catastrophic. */
    if (strcmp(resolved_path, "/") == 0) {
        errno = EPERM;
        return -1;
    }

    root_fd = open(resolved_path, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (root_fd < 0) {
        return -1;
    }

    walk_directory(root_fd, apply, stats);
    return 0;
}

bool fs_is_valid_project_name(const char *name)
{
    const unsigned char *cursor;

    if ((name == NULL) || (name[0] == '\0') || (strcmp(name, ".") == 0) ||
        (strcmp(name, "..") == 0) || (strlen(name) > 128U)) {
        return false;
    }

    cursor = (const unsigned char *)name;
    while (*cursor != '\0') {
        const bool is_lowercase = (*cursor >= (unsigned char)'a') && (*cursor <= (unsigned char)'z');
        const bool is_uppercase = (*cursor >= (unsigned char)'A') && (*cursor <= (unsigned char)'Z');
        const bool is_digit = (*cursor >= (unsigned char)'0') && (*cursor <= (unsigned char)'9');
        const bool is_safe_symbol = (*cursor == (unsigned char)'_') ||
                                    (*cursor == (unsigned char)'-') ||
                                    (*cursor == (unsigned char)'.');
        if (!(is_lowercase || is_uppercase || is_digit || is_safe_symbol)) {
            return false;
        }
        cursor++;
    }

    return true;
}

static int make_directory(const char *path, bool force)
{
    struct stat path_info;

    if (mkdir(path, 0755) == 0) {
        return 0;
    }

    if ((errno == EEXIST) && force && (lstat(path, &path_info) == 0) && S_ISDIR(path_info.st_mode)) {
        return 0;
    }

    return -1;
}

static int join_path(char *destination, size_t capacity, const char *left, const char *right)
{
    const int written = snprintf(destination, capacity, "%s/%s", left, right);

    if ((written < 0) || ((size_t)written >= capacity)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    return 0;
}

static int create_text_file(const char *path, const char *contents, bool force)
{
    const int file_fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    size_t total_written = 0U;
    const size_t length = strlen(contents);

    if (file_fd < 0) {
        if (force && (errno == EEXIST)) {
            return 0; /* --force is additive, never destructive. */
        }
        return -1;
    }

    while (total_written < length) {
        const ssize_t count = write(file_fd, contents + total_written, length - total_written);
        if (count < 0) {
            const int saved_errno = errno;
            (void)close(file_fd);
            (void)unlink(path); /* Remove only the partial file created above. */
            errno = saved_errno;
            return -1;
        }
        total_written += (size_t)count;
    }

    if (close(file_fd) != 0) {
        return -1;
    }
    return 0;
}

bool fs_parse_language(const char *value, enum scaffold_language *language)
{
    if ((value == NULL) || (language == NULL)) {
        return false;
    }
    if (strcmp(value, "generic") == 0) {
        *language = SCAFFOLD_LANGUAGE_GENERIC;
    } else if (strcmp(value, "c") == 0) {
        *language = SCAFFOLD_LANGUAGE_C;
    } else if (strcmp(value, "python") == 0) {
        *language = SCAFFOLD_LANGUAGE_PYTHON;
    } else if ((strcmp(value, "node") == 0) || (strcmp(value, "javascript") == 0)) {
        *language = SCAFFOLD_LANGUAGE_NODE;
    } else if (strcmp(value, "go") == 0) {
        *language = SCAFFOLD_LANGUAGE_GO;
    } else if (strcmp(value, "rust") == 0) {
        *language = SCAFFOLD_LANGUAGE_RUST;
    } else {
        return false;
    }
    return true;
}

bool fs_parse_model(const char *value, enum scaffold_model *model)
{
    if ((value == NULL) || (model == NULL)) {
        return false;
    }
    if (strcmp(value, "cli") == 0) {
        *model = SCAFFOLD_MODEL_CLI;
    } else if ((strcmp(value, "library") == 0) || (strcmp(value, "lib") == 0)) {
        *model = SCAFFOLD_MODEL_LIBRARY;
    } else if ((strcmp(value, "service") == 0) || (strcmp(value, "api") == 0)) {
        *model = SCAFFOLD_MODEL_SERVICE;
    } else {
        return false;
    }
    return true;
}

const char *fs_language_name(enum scaffold_language language)
{
    switch (language) {
    case SCAFFOLD_LANGUAGE_GENERIC: return "generic";
    case SCAFFOLD_LANGUAGE_C: return "c";
    case SCAFFOLD_LANGUAGE_PYTHON: return "python";
    case SCAFFOLD_LANGUAGE_NODE: return "node";
    case SCAFFOLD_LANGUAGE_GO: return "go";
    case SCAFFOLD_LANGUAGE_RUST: return "rust";
    default: return "unknown";
    }
}

const char *fs_model_name(enum scaffold_model model)
{
    switch (model) {
    case SCAFFOLD_MODEL_CLI: return "cli";
    case SCAFFOLD_MODEL_LIBRARY: return "library";
    case SCAFFOLD_MODEL_SERVICE: return "service";
    default: return "unknown";
    }
}

static int create_directories(const char *root, const char *const directories[], size_t count,
                              bool force)
{
    char destination[PATH_BUFFER_SIZE];
    size_t index;

    for (index = 0U; index < count; index++) {
        if ((join_path(destination, sizeof(destination), root, directories[index]) != 0) ||
            (make_directory(destination, force) != 0)) {
            return -1;
        }
    }
    return 0;
}

static int create_root_file(const char *root, const char *relative_path, const char *contents,
                            bool force)
{
    char destination[PATH_BUFFER_SIZE];

    if (join_path(destination, sizeof(destination), root, relative_path) != 0) {
        return -1;
    }
    return create_text_file(destination, contents, force);
}

/* Convert a valid project name into an import/package identifier. */
static void make_identifier(const char *project_name, char *identifier, size_t capacity)
{
    size_t input = 0U;
    size_t output = 0U;

    if ((project_name[0] >= '0') && (project_name[0] <= '9')) {
        (void)snprintf(identifier, capacity, "project_");
        output = strlen(identifier);
    }

    while ((project_name[input] != '\0') && (output + 1U < capacity)) {
        const char character = project_name[input++];
        if ((character >= 'A') && (character <= 'Z')) {
            identifier[output++] = (char)(character - 'A' + 'a');
        } else if (((character >= 'a') && (character <= 'z')) ||
                   ((character >= '0') && (character <= '9'))) {
            identifier[output++] = character;
        } else {
            identifier[output++] = '_';
        }
    }
    identifier[output] = '\0';
}

static const char *gitignore_for(enum scaffold_language language)
{
    switch (language) {
    case SCAFFOLD_LANGUAGE_C:
        return ".DS_Store\n*.tmp\nbuild/\n*.o\n*.d\n";
    case SCAFFOLD_LANGUAGE_PYTHON:
        return ".DS_Store\n*.tmp\n__pycache__/\n*.py[cod]\n.venv/\n.pytest_cache/\n.mypy_cache/\n";
    case SCAFFOLD_LANGUAGE_NODE:
        return ".DS_Store\n*.tmp\nnode_modules/\ncoverage/\n.env\n";
    case SCAFFOLD_LANGUAGE_GO:
        return ".DS_Store\n*.tmp\nbin/\n*.test\n";
    case SCAFFOLD_LANGUAGE_RUST:
        return ".DS_Store\n*.tmp\ntarget/\n";
    case SCAFFOLD_LANGUAGE_GENERIC:
    default:
        return ".DS_Store\n*.tmp\n.cache/\n";
    }
}

static int create_common_files(const char *root, const char *project_name,
                               const struct scaffold_options *options)
{
    char readme[PATH_BUFFER_SIZE];
    const int written = snprintf(readme, sizeof(readme),
                                 "# %s\n\nGenerated by BOLT.\n\n"
                                 "- Language profile: `%s`\n"
                                 "- Project archetype: `%s`\n\n"
                                 "Replace this starter text with the project's purpose and setup instructions.\n",
                                 project_name, fs_language_name(options->language),
                                 fs_model_name(options->model));

    if ((written < 0) || ((size_t)written >= sizeof(readme))) {
        errno = ENAMETOOLONG;
        return -1;
    }
    if (create_root_file(root, ".gitignore", gitignore_for(options->language), options->force) != 0) {
        return -1;
    }
    return create_root_file(root, "README.md", readme, options->force);
}

static int scaffold_c(const char *root, const char *project_name,
                      const struct scaffold_options *options)
{
    static const char *const directories[] = {"src", "include", "tests", "docs", "scripts", "build"};
    const char *source;

    if (create_directories(root, directories, sizeof(directories) / sizeof(directories[0]),
                           options->force) != 0) {
        return -1;
    }

    if (options->model == SCAFFOLD_MODEL_LIBRARY) {
        if (create_root_file(root, "include/project.h",
                             "#ifndef PROJECT_H\n#define PROJECT_H\n\n"
                             "/* Public declarations belong here. */\n\n#endif /* PROJECT_H */\n",
                             options->force) != 0) {
            return -1;
        }
        source = "#include \"project.h\"\n\n/* Library implementation belongs here. */\n";
        return create_root_file(root, "src/project.c", source, options->force);
    }

    source = (options->model == SCAFFOLD_MODEL_SERVICE)
                 ? "#include <stdio.h>\n\nint main(void)\n{\n"
                   "    (void)puts(\"Service starter: add your listener here.\");\n    return 0;\n}\n"
                 : "#include <stdio.h>\n\nint main(void)\n{\n"
                   "    (void)puts(\"Hello from BOLT!\");\n    return 0;\n}\n";
    (void)project_name; /* Kept in the common README; C's starter stays generic. */
    return create_root_file(root, "src/main.c", source, options->force);
}

static int scaffold_python(const char *root, const char *project_name,
                           const struct scaffold_options *options)
{
    static const char *const directories[] = {"src", "tests", "docs", "scripts"};
    char identifier[256];
    char relative[PATH_BUFFER_SIZE];
    char contents[PATH_BUFFER_SIZE];
    int written;

    if (create_directories(root, directories, sizeof(directories) / sizeof(directories[0]),
                           options->force) != 0) {
        return -1;
    }
    make_identifier(project_name, identifier, sizeof(identifier));
    (void)snprintf(relative, sizeof(relative), "src/%s", identifier);
    if (create_directories(root, (const char *const[]){relative}, 1U, options->force) != 0) {
        return -1;
    }
    (void)snprintf(relative, sizeof(relative), "src/%s/__init__.py", identifier);
    if (create_root_file(root, relative, "\"\"\"Public package API.\"\"\"\n", options->force) != 0) {
        return -1;
    }

    if (options->model == SCAFFOLD_MODEL_CLI) {
        written = snprintf(contents, sizeof(contents),
                           "[build-system]\nrequires = [\"setuptools>=68\"]\nbuild-backend = \"setuptools.build_meta\"\n\n"
                           "[project]\nname = \"%s\"\nversion = \"0.1.0\"\nrequires-python = \">=3.10\"\n\n"
                           "[project.scripts]\n%s = \"%s.main:main\"\n",
                           project_name, identifier, identifier);
    } else {
        written = snprintf(contents, sizeof(contents),
                           "[build-system]\nrequires = [\"setuptools>=68\"]\nbuild-backend = \"setuptools.build_meta\"\n\n"
                           "[project]\nname = \"%s\"\nversion = \"0.1.0\"\nrequires-python = \">=3.10\"\n",
                           project_name);
    }
    if ((written < 0) || ((size_t)written >= sizeof(contents))) {
        errno = ENAMETOOLONG;
        return -1;
    }
    if (create_root_file(root, "pyproject.toml", contents, options->force) != 0) {
        return -1;
    }

    if (options->model == SCAFFOLD_MODEL_LIBRARY) {
        (void)snprintf(relative, sizeof(relative), "src/%s/core.py", identifier);
        return create_root_file(root, relative,
                                "def hello() -> str:\n    return \"Hello from the library.\"\n",
                                options->force);
    }
    if (options->model == SCAFFOLD_MODEL_SERVICE) {
        (void)snprintf(relative, sizeof(relative), "src/%s/app.py", identifier);
        return create_root_file(root, relative,
                                "from http.server import HTTPServer, BaseHTTPRequestHandler\n\n"
                                "class Handler(BaseHTTPRequestHandler):\n"
                                "    def do_GET(self):\n"
                                "        self.send_response(200); self.end_headers(); self.wfile.write(b'OK')\n\n"
                                "HTTPServer(('127.0.0.1', 8000), Handler).serve_forever()\n",
                                options->force);
    }
    (void)snprintf(relative, sizeof(relative), "src/%s/main.py", identifier);
    return create_root_file(root, relative,
                            "import argparse\n\ndef main() -> None:\n"
                            "    parser = argparse.ArgumentParser()\n    parser.parse_args()\n"
                            "    print('Hello from BOLT')\n\nif __name__ == '__main__':\n    main()\n",
                            options->force);
}

static int scaffold_node(const char *root, const char *project_name,
                         const struct scaffold_options *options)
{
    static const char *const directories[] = {"src", "test", "docs", "scripts"};
    char package_json[PATH_BUFFER_SIZE];
    char identifier[256];
    int written;

    if (create_directories(root, directories, sizeof(directories) / sizeof(directories[0]),
                           options->force) != 0) {
        return -1;
    }
    make_identifier(project_name, identifier, sizeof(identifier));
    if (options->model == SCAFFOLD_MODEL_CLI) {
        written = snprintf(package_json, sizeof(package_json),
                           "{\n  \"name\": \"%s\",\n  \"version\": \"0.1.0\",\n"
                           "  \"private\": true,\n  \"type\": \"module\",\n"
                           "  \"bin\": { \"%s\": \"src/cli.js\" },\n"
                           "  \"scripts\": { \"start\": \"node src/cli.js\" }\n}\n",
                           project_name, identifier);
    } else if (options->model == SCAFFOLD_MODEL_SERVICE) {
        written = snprintf(package_json, sizeof(package_json),
                           "{\n  \"name\": \"%s\",\n  \"version\": \"0.1.0\",\n"
                           "  \"private\": true,\n  \"type\": \"module\",\n"
                           "  \"scripts\": { \"start\": \"node src/server.js\" }\n}\n", project_name);
    } else {
        written = snprintf(package_json, sizeof(package_json),
                           "{\n  \"name\": \"%s\",\n  \"version\": \"0.1.0\",\n"
                           "  \"private\": true,\n  \"type\": \"module\",\n"
                           "  \"main\": \"src/index.js\"\n}\n", project_name);
    }
    if ((written < 0) || ((size_t)written >= sizeof(package_json))) {
        errno = ENAMETOOLONG;
        return -1;
    }
    if (create_root_file(root, "package.json", package_json, options->force) != 0) {
        return -1;
    }
    if (options->model == SCAFFOLD_MODEL_LIBRARY) {
        return create_root_file(root, "src/index.js",
                                "export function hello() { return 'Hello from the library'; }\n",
                                options->force);
    }
    if (options->model == SCAFFOLD_MODEL_SERVICE) {
        return create_root_file(root, "src/server.js",
                                "import http from 'node:http';\n\nhttp.createServer((_, response) => {\n"
                                "  response.writeHead(200); response.end('OK\\n');\n}).listen(3000);\n",
                                options->force);
    }
    return create_root_file(root, "src/cli.js",
                            "#!/usr/bin/env node\nconsole.log('Hello from BOLT');\n", options->force);
}

static int scaffold_go(const char *root, const char *project_name,
                       const struct scaffold_options *options)
{
    static const char *const directories[] = {"cmd", "internal", "pkg", "tests", "docs", "scripts"};
    char identifier[256];
    char relative[PATH_BUFFER_SIZE];
    char contents[PATH_BUFFER_SIZE];
    int written;

    if (create_directories(root, directories, sizeof(directories) / sizeof(directories[0]),
                           options->force) != 0) {
        return -1;
    }
    make_identifier(project_name, identifier, sizeof(identifier));
    written = snprintf(contents, sizeof(contents), "module example.com/%s\n\ngo 1.22\n", project_name);
    if ((written < 0) || ((size_t)written >= sizeof(contents))) {
        errno = ENAMETOOLONG;
        return -1;
    }
    if (create_root_file(root, "go.mod", contents, options->force) != 0) {
        return -1;
    }
    if (options->model == SCAFFOLD_MODEL_LIBRARY) {
        (void)snprintf(relative, sizeof(relative), "pkg/%s", identifier);
        if (create_directories(root, (const char *const[]){relative}, 1U, options->force) != 0) {
            return -1;
        }
        (void)snprintf(relative, sizeof(relative), "pkg/%s/%s.go", identifier, identifier);
        written = snprintf(contents, sizeof(contents), "package %s\n\nfunc Hello() string { return \"Hello from the library\" }\n", identifier);
        if ((written < 0) || ((size_t)written >= sizeof(contents))) {
            errno = ENAMETOOLONG;
            return -1;
        }
        return create_root_file(root, relative, contents, options->force);
    }
    (void)snprintf(relative, sizeof(relative), "cmd/%s", identifier);
    if (create_directories(root, (const char *const[]){relative}, 1U, options->force) != 0) {
        return -1;
    }
    (void)snprintf(relative, sizeof(relative), "cmd/%s/main.go", identifier);
    return create_root_file(root, relative,
                            (options->model == SCAFFOLD_MODEL_SERVICE)
                                ? "package main\n\nimport (\n\t\"fmt\"\n\t\"net/http\"\n)\n\nfunc main() {\n"
                                  "  http.HandleFunc(\"/\", func(w http.ResponseWriter, _ *http.Request) { fmt.Fprintln(w, \"OK\") })\n"
                                  "  _ = http.ListenAndServe(\":8080\", nil)\n}\n"
                                : "package main\n\nimport \"fmt\"\n\nfunc main() { fmt.Println(\"Hello from BOLT\") }\n",
                            options->force);
}

static int scaffold_rust(const char *root, const char *project_name,
                         const struct scaffold_options *options)
{
    static const char *const directories[] = {"src", "tests", "examples", "docs", "scripts"};
    char cargo_toml[PATH_BUFFER_SIZE];
    int written;

    if (create_directories(root, directories, sizeof(directories) / sizeof(directories[0]),
                           options->force) != 0) {
        return -1;
    }
    written = snprintf(cargo_toml, sizeof(cargo_toml),
                       "[package]\nname = \"%s\"\nversion = \"0.1.0\"\nedition = \"2021\"\n", project_name);
    if ((written < 0) || ((size_t)written >= sizeof(cargo_toml))) {
        errno = ENAMETOOLONG;
        return -1;
    }
    if (create_root_file(root, "Cargo.toml", cargo_toml, options->force) != 0) {
        return -1;
    }
    if (options->model == SCAFFOLD_MODEL_LIBRARY) {
        return create_root_file(root, "src/lib.rs",
                                "pub fn hello() -> &'static str { \"Hello from the library\" }\n",
                                options->force);
    }
    return create_root_file(root, "src/main.rs",
                            (options->model == SCAFFOLD_MODEL_SERVICE)
                                ? "fn main() { println!(\"Service starter: add your runtime and routes here.\"); }\n"
                                : "fn main() { println!(\"Hello from BOLT\"); }\n",
                            options->force);
}

static int scaffold_generic(const char *root, const struct scaffold_options *options)
{
    static const char *const directories[] = {"src", "tests", "docs", "scripts"};

    if (create_directories(root, directories, sizeof(directories) / sizeof(directories[0]),
                           options->force) != 0) {
        return -1;
    }
    return create_root_file(root, "docs/architecture.md",
                            "# Architecture\n\nDescribe the boundaries, interfaces, and runtime model here.\n",
                            options->force);
}

int fs_create_scaffold(const char *path, const char *project_name,
                       const struct scaffold_options *options)
{
    if ((path == NULL) || (project_name == NULL) || (options == NULL) ||
        (strcmp(fs_language_name(options->language), "unknown") == 0) ||
        (strcmp(fs_model_name(options->model), "unknown") == 0)) {
        errno = EINVAL;
        return -1;
    }
    if (make_directory(path, options->force) != 0) {
        return -1;
    }
    if (create_common_files(path, project_name, options) != 0) {
        return -1;
    }

    switch (options->language) {
    case SCAFFOLD_LANGUAGE_C:
        return scaffold_c(path, project_name, options);
    case SCAFFOLD_LANGUAGE_PYTHON:
        return scaffold_python(path, project_name, options);
    case SCAFFOLD_LANGUAGE_NODE:
        return scaffold_node(path, project_name, options);
    case SCAFFOLD_LANGUAGE_GO:
        return scaffold_go(path, project_name, options);
    case SCAFFOLD_LANGUAGE_RUST:
        return scaffold_rust(path, project_name, options);
    case SCAFFOLD_LANGUAGE_GENERIC:
        return scaffold_generic(path, options);
    default:
        errno = EINVAL;
        return -1;
    }
}
