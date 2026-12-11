#!/usr/bin/env bash
set -euo pipefail

actual=$("$1")
expected=$2
if [[ "$actual" != "$expected" ]]; then
    printf 'Expected: %s\nActual: %s\n' "$expected" "$actual" >&2
    exit 1
fi
printf '%s\n' "$actual"
