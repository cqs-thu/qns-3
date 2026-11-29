#!/bin/bash
#
# Copyright (c) 2024 The qns-3 authors
#
# SPDX-License-Identifier: GPL-2.0-only
#
# Report the Doxygen warnings of the quantum module, the way ns-3 finds them.
#
# ns-3 checks its documentation with doc/doxygen.warnings.report.sh: Doxygen
# reads the whole tree and reports every element without documentation. This
# script does the same, but it needs no build and writes no HTML, and it
# prints only the warnings of this module. It fails if there is one.
#
# Run it in the ns-3 directory, with the module in contrib/quantum:
#
#   contrib/quantum/utils/check-doxygen.sh
#
# Doxygen must be on the PATH, or the environment variable DOXYGEN must hold
# its path. The CI uses Doxygen 1.13.2. A run takes about one minute.

set -euo pipefail

doxygen=${DOXYGEN:-doxygen}
if [ ! -f doc/doxygen.conf ] || [ ! -d contrib/quantum ]; then
    echo "Run this script in the ns-3 directory, with the module in contrib/quantum" >&2
    exit 2
fi
if ! command -v "$doxygen" > /dev/null; then
    echo "Doxygen was not found: install it, or set DOXYGEN to its path" >&2
    exit 2
fi

out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

# The configuration of ns-3, then the settings that its warnings script adds:
# report what is not documented, draw no graph. The warnings come from reading
# the sources, so no output format is needed.
{
    cat doc/doxygen.conf
    cat << SETTINGS
EXTRACT_ALL = no
WARNINGS = no
WARN_LOGFILE = $out/warnings.log
OUTPUT_DIRECTORY = $out
GENERATE_HTML = no
SOURCE_BROWSER = no
HAVE_DOT = no
CLASS_GRAPH = no
COLLABORATION_GRAPH = no
GROUP_GRAPHS = no
INCLUDE_GRAPH = no
INCLUDED_BY_GRAPH = no
CALL_GRAPH = no
CALLER_GRAPH = no
GRAPHICAL_HIERARCHY = no
DIRECTORY_GRAPH = no
SETTINGS
} > "$out/Doxyfile"

if ! "$doxygen" "$out/Doxyfile" > "$out/stdout.log" 2> "$out/stderr.log"; then
    echo "Doxygen failed:" >&2
    tail -20 "$out/stderr.log" >&2
    exit 2
fi

# Doxygen names a file by its real path. That path is not contrib/quantum when
# the module is a symbolic link, so both spellings are looked for.
module=$(cd contrib/quantum && pwd -P)
warnings=$(grep -F -e "$module/" -e "contrib/quantum/" "$out/warnings.log" |
    sed -e "s#$module/##" -e "s#^.*contrib/quantum/##" | sort -u || true)
if [ -n "$warnings" ]; then
    echo "$warnings"
    echo "$(echo "$warnings" | wc -l) Doxygen warning(s) in the quantum module" >&2
    exit 1
fi
echo "No Doxygen warning in the quantum module (Doxygen $("$doxygen" --version))"
