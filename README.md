# BOLT ⚡

**Bootstrap, Organize, and Lighten Trees** — a fast, safe, multi-language project bootstrapper written in C.

BOLT gives every project the same reliable starting point without forcing every project into the same ecosystem. Pick a language profile and an archetype, or use the generic profile when your stack is not built in yet. No runtime, no package manager, no network calls—just a small POSIX binary.

## Why BOLT?

- **Fast by design:** compiled C, direct directory-descriptor traversal, and no interpreter startup.
- **Universal foundation:** dedicated profiles for C, Python, Node/JavaScript, Go, and Rust; a generic profile covers every other language or framework.
- **Archetype-driven:** generate a `cli`, `library`, or `service` foundation from the same predictable command.
- **Safe defaults:** `clean` is always a dry run until you explicitly pass `--apply`.
- **Symlink-aware:** it never follows or deletes symbolic links.

## Installation

Requirements: a C11 compiler, `make`, and a POSIX-compatible system (Linux, macOS, BSD, or WSL).

```sh
git clone https://github.com/your-org/bolt.git
cd bolt
make
./bin/bolt --help
```

The build uses strict warnings and treats them as errors. To install it:

```sh
sudo make install PREFIX=/usr/local
```

## Universal scaffolding

```sh
# The stack-neutral baseline for any language or framework
bolt init catalog-engine

# A native CLI
bolt init telemetry --language c --model cli

# A distributable Python package
bolt init data-kit --language python --model library

# A JavaScript service with an npm start script
bolt init edge-gateway --language node --model service

# Go and Rust projects
bolt init worker --language go --model cli
bolt init core-types --language rust --model library
```

Discover the stable profile names at runtime:

```sh
bolt init --list-languages
bolt init --list-models
```

| Language profile | Generated foundation |
| --- | --- |
| `generic` | `src/`, `tests/`, `docs/`, `scripts/`, architecture notes |
| `c` | `src/`, `include/`, `tests/`, `build/` and a model-appropriate C entry point |
| `python` | `pyproject.toml`, a `src/` package, tests, and a CLI/library/service starter |
| `node` | ESM `package.json`, `src/`, tests, and runnable CLI/service starters |
| `go` | `go.mod`, `cmd/`, `internal/`, `pkg/`, tests, and model-specific Go code |
| `rust` | `Cargo.toml`, `src/`, integration tests, examples, and a starter crate |

`javascript` is accepted as an alias for the `node` profile. The generic profile is intentional: adding an opinionated framework or a new language should be a small profile implementation, not a rewrite of the CLI.

Pass `--force` only when adding missing files to an existing directory. It is additive and will not overwrite your work.

## Cross-language cleanup

Preview disposable files first:

```sh
bolt clean ./monorepo
```

Apply exactly the displayed cleanup:

```sh
bolt clean ./monorepo --apply
```

The conservative built-in targets cover common cross-language waste: `.DS_Store`, `node_modules/`, Python bytecode and test/type-checker caches, `.cache/`, Rust/Java build `target/` directories, temporary files, and common Node logs. It refuses to clean `/`, never follows symlinks, and reports any filesystem error with a non-zero exit status.

## Architecture

```text
main.c              command dispatch
src/commands.c      CLI parsing and user-facing summaries
src/fs.c            safe cleanup + language/profile scaffold registry
src/util.c          consistent system-error diagnostics
include/bolt/*.h    stable module contracts
tests/smoke.sh      profile and cleanup regression test
```

Adding a language means extending the profile enum/parser, its scaffold function, and the smoke test—no CLI rewrite required.

## Documentation

- [Architecture](docs/ARCHITECTURE.md) — module boundaries, profile registry, and error contract.
- [Safety model](docs/SAFETY.md) — deletion guardrails and supported cleanup targets.
- [Development guide](docs/DEVELOPMENT.md) — build, test, and manual acceptance checks.
- [Contributing](CONTRIBUTING.md) — pull-request expectations and adding a language profile.
- [Changelog](CHANGELOG.md) — release notes.

## Contributing

Small, well-tested patches are exactly what BOLT is built for. Keep defaults conservative, preserve dry-run semantics, and add a test for user-visible behavior.

### Good First Issues

- Add a TypeScript profile with `tsconfig.json` and typed starters.
- Add Java, Kotlin, .NET, Ruby, PHP, and Zig profiles.
- Introduce a `--template-dir` option for user-owned local templates.
- Add a JSON manifest describing each profile and its generated files.
- Add path-aware `--verbose` cleanup output and permission-denied tests.
- Create release builds for macOS, Linux, and Windows-native backends.

Before opening a PR:

```sh
make clean
make
make test
```

## License

Released under the [MIT License](LICENSE).
