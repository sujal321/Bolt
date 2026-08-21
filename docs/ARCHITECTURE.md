# Architecture

BOLT is deliberately split into small C modules so new language profiles and cleanup rules do not leak into process startup or option parsing.

```text
main.c
  └── dispatches a subcommand
        ├── src/commands.c  parses CLI arguments and prints summaries
        └── src/fs.c        creates scaffolds and walks/removes filesystem entries
              └── src/util.c  prints errno-aware diagnostics
```

## Scaffolding model

Every `init` invocation is represented by `struct scaffold_options`:

- a `scaffold_language` profile (`generic`, `c`, `python`, `node`, `go`, or `rust`)
- a `scaffold_model` archetype (`cli`, `library`, or `service`)
- an additive `force` flag

`src/commands.c` turns command-line names into those enums. `src/fs.c` owns the profile registry, shared files, and language-specific generated files. To add a profile, add an enum value, parser/name mappings, one scaffold function, a `switch` branch, documentation, and a smoke-test case.

## Error contract

- Usage errors return `64`.
- Operational failures return `1` with an errno-aware message on stderr.
- `clean` continues after recoverable traversal errors, counts them, and exits `1` when any occurred.
- Files created by `init` use `O_CREAT | O_EXCL`; `--force` skips an existing file rather than overwriting it.

## Portable boundary

The current backend targets POSIX systems with `openat`, `fstatat`, `unlinkat`, and `O_NOFOLLOW`. This is intentional: these APIs make safe, descriptor-relative cleanup possible. A Windows-native backend should implement the same public contracts in `include/bolt/fs.h`.
