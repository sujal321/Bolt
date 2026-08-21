# Development guide

## Prerequisites

- C11 compiler (`cc`, Clang, or GCC)
- GNU-compatible `make`
- POSIX shell utilities for the smoke test

## Build and test

```sh
make clean
make
make test
```

The Makefile treats warnings as errors. Do not weaken the warning set to accommodate a change; fix the warning or document a narrowly scoped portability exception.

## Manual acceptance checks

```sh
./bin/bolt init demo --language python --model library
./bin/bolt init --list-languages
./bin/bolt clean ./demo
./bin/bolt clean ./demo --apply
```

Check that a dry run leaves files untouched, `--force` does not overwrite an existing scaffold file, and a symlink inside a cleanup tree is preserved.
