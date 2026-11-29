#!/bin/bash
#
# Copyright (c) 2024 The qns-3 authors
#
# SPDX-License-Identifier: GPL-2.0-only
#
# Run clang-tidy on every source file of the quantum module, with the checks
# of ns-3 (the file .clang-tidy of the ns-3 directory). It fails if there is a
# finding.
#
# Run it in the ns-3 directory, after ./ns3 configure and ./ns3 build; the
# checks need the compile commands and the headers that the build generates:
#
#   contrib/quantum/utils/check-clang-tidy.sh [argument of clang-tidy ...]
#
# clang-tidy must be on the PATH, or the environment variable CLANG_TIDY must
# hold its path. The CI uses version 20. On a machine with several versions of
# GCC, name the one that built ns-3, for example
#
#   contrib/quantum/utils/check-clang-tidy.sh \
#       --extra-arg=--gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/11

set -euo pipefail

tidy=${CLANG_TIDY:-clang-tidy}
if [ ! -f cmake-cache/compile_commands.json ] || [ ! -d contrib/quantum ]; then
    echo "Run this script in the ns-3 directory, after ./ns3 configure and ./ns3 build," >&2
    echo "with the module in contrib/quantum" >&2
    exit 2
fi
if ! command -v "$tidy" > /dev/null; then
    echo "clang-tidy was not found: install it, or set CLANG_TIDY to its path" >&2
    exit 2
fi

log=$(mktemp)
trap 'rm -f "$log"' EXIT

# The compile commands are those of GCC; clang does not know all of its flags.
find contrib/quantum/model contrib/quantum/helper contrib/quantum/test contrib/quantum/examples \
    -maxdepth 1 -name '*.cc' | sort |
    xargs -P "$(nproc)" -I{} "$tidy" -p cmake-cache --quiet \
        --extra-arg=-Wno-unknown-warning-option \
        --extra-arg=-Wno-unused-command-line-argument \
        "$@" {} > "$log" 2>&1 || true

findings=$(grep -E "(warning|error):" "$log" | sort -u || true)
if [ -n "$findings" ]; then
    echo "$findings"
    echo "$(echo "$findings" | wc -l) clang-tidy finding(s) in the quantum module" >&2
    exit 1
fi
echo "No clang-tidy finding in the quantum module ($("$tidy" --version | grep -o 'version [0-9.]*'))"
