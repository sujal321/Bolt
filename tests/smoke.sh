#!/usr/bin/env sh
# A small, dependency-free check that keeps the command contract honest.
set -eu

binary=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
fixture=$(mktemp -d)
trap 'rm -rf "$fixture"' EXIT INT TERM

(
    cd "$fixture"
    "$binary" init sample >/dev/null
    "$binary" init c-cli --language c >/dev/null
    "$binary" init python-lib --language python --model library >/dev/null
    "$binary" init node-service --language node --model service >/dev/null
    "$binary" init go-cli --language go >/dev/null
    "$binary" init rust-lib --language rust --model library >/dev/null
)
test -f "$fixture/sample/docs/architecture.md"
test -f "$fixture/c-cli/src/main.c"
test -f "$fixture/python-lib/pyproject.toml"
test -f "$fixture/python-lib/src/python_lib/core.py"
test -f "$fixture/node-service/src/server.js"
test -f "$fixture/go-cli/go.mod"
test -f "$fixture/rust-lib/src/lib.rs"

mkdir -p "$fixture/clean-me/nested/node_modules"
mkdir -p "$fixture/clean-me/python/__pycache__" "$fixture/clean-me/rust/target"
touch "$fixture/clean-me/nested/.DS_Store" "$fixture/clean-me/temporary.tmp" \
    "$fixture/clean-me/python/module.pyc"
"$binary" clean "$fixture/clean-me" >/dev/null
test -d "$fixture/clean-me/nested/node_modules"
test -d "$fixture/clean-me/python/__pycache__"
"$binary" clean "$fixture/clean-me" --apply >/dev/null
test ! -e "$fixture/clean-me/nested/node_modules"
test ! -e "$fixture/clean-me/nested/.DS_Store"
test ! -e "$fixture/clean-me/python/__pycache__"
test ! -e "$fixture/clean-me/rust/target"
