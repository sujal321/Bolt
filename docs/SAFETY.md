# Safety model

`bolt clean` is destructive only when explicitly invoked with `--apply`. Without it, BOLT performs a dry run and prints every candidate name it finds.

## Guardrails

- The filesystem root (`/`) is rejected.
- The cleaner resolves and opens the requested root as a directory.
- Recursive traversal is descriptor-relative: it uses `openat`, `fstatat`, and `unlinkat` instead of constructing shell commands.
- Symbolic links are inspected with `AT_SYMLINK_NOFOLLOW` and are skipped. Directory opens require `O_NOFOLLOW`.
- A directory removal that encounters a protected symlink fails safely rather than removing the link.

## Built-in targets

BOLT deliberately limits itself to common generated artifacts: `.DS_Store`, `node_modules`, Python caches, `.cache`, Rust/Java `target`, temporary files, Python bytecode, and familiar Node error logs.

Before broadening these defaults, consider whether a directory name could contain user-authored source material. Prefer an opt-in profile or explicit future flag over a destructive global default.

## Reporting a security issue

Do not post unpatched vulnerability details in a public issue. Contact the maintainers privately through the repository security-advisory channel once it is configured.
