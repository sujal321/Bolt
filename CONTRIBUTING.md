# Contributing to BOLT

Thanks for helping keep BOLT fast, conservative, and easy to maintain.

## Before you code

1. Read the [architecture guide](docs/ARCHITECTURE.md) and [safety model](docs/SAFETY.md).
2. Search existing issues before opening a new one.
3. For a feature that changes cleanup behavior, open an issue first so maintainers can review the risk.

## Pull requests

- Keep each pull request focused on one user-visible change.
- Preserve dry-run behavior and do not make existing cleanup targets broader without explicit discussion.
- Add or update a smoke-test case for every profile or cleanup-rule change.
- Build and test locally with `make clean && make && make test`.
- Explain the safety impact in the PR description when filesystem behavior changes.

## Adding a language profile

1. Add the language enum and name parser in `src/fs.c`.
2. Add a dedicated scaffold function with minimal, runnable starter files.
3. Update the profile switch and README table.
4. Add a representative case to `tests/smoke.sh`.

Do not add a framework dependency to the core binary. Profiles generate files only; they never download packages or call a package manager.
