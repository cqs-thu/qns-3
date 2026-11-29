#!/usr/bin/env python3
#
# Copyright (c) 2024 The qns-3 authors
#
# SPDX-License-Identifier: GPL-2.0-only

"""Line and function coverage of the quantum module, from gcov alone.

ns-3 has a coverage target of its own (./ns3 configure --enable-gcov), which
needs lcov. This script needs only gcov, which comes with GCC. In the ns-3
directory, with the module in contrib/quantum:

    CXXFLAGS=--coverage LDFLAGS=--coverage ./ns3 configure --enable-tests --enable-examples
    ./ns3 build
    ./test.py -s quantum
    python3 contrib/quantum/utils/coverage.py --uncovered

The script reads the counters that the programs wrote when they ran, so it
reports the coverage of everything that ran since the build: the test suite
in the lines above. Delete the files cmake-cache/**/*.gcda to start again.

The environment variable GCOV names the gcov program if it is not "gcov"; it
must belong to the compiler that built ns-3. The test suite itself and the
examples are not counted, only model/ and helper/.
"""

import argparse
import glob
import json
import os
import subprocess
import sys


## Run gcov on every counter file and merge the counts per line and per function.
#
#  @param objects Directory with the object files of the quantum library.
#  @param module Real path of the module.
#  @return Two dictionaries: file -> {line: count} and file -> {function: count}.
def read_counters(objects, module):
    gcov = os.environ.get("GCOV", "gcov")
    lines = {}
    functions = {}
    for gcda in sorted(glob.glob(os.path.join(objects, "**", "*.gcda"), recursive=True)):
        report = subprocess.run(
            [gcov, "--json-format", "--stdout", "--demangled-names", gcda],
            capture_output=True,
            text=True,
            cwd=os.path.dirname(gcda),
            check=True,
        ).stdout
        for document in report.splitlines():
            if not document.startswith("{"):
                continue
            data = json.loads(document)
            # gcov names a source file relative to the directory of the compilation.
            base = data.get("current_working_directory", os.getcwd())
            for source in data["files"]:
                path = os.path.realpath(os.path.join(base, source["file"]))
                if not path.startswith(module + os.sep):
                    continue
                name = os.path.relpath(path, module)
                if not name.startswith(("model" + os.sep, "helper" + os.sep)):
                    continue
                file_lines = lines.setdefault(name, {})
                for line in source["lines"]:
                    number = line["line_number"]
                    file_lines[number] = max(file_lines.get(number, 0), line["count"])
                file_functions = functions.setdefault(name, {})
                for function in source["functions"]:
                    label = function.get("demangled_name", function["name"])
                    file_functions[label] = max(
                        file_functions.get(label, 0), function["execution_count"]
                    )
    return lines, functions


## Print the coverage of each file of the module, and the total.
def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--uncovered", action="store_true", help="also list the functions that never ran"
    )
    args = parser.parse_args()

    objects = os.path.abspath(
        os.path.join("cmake-cache", "contrib", "quantum", "CMakeFiles", "quantum.dir")
    )
    if not os.path.isdir(objects):
        sys.exit("Run this script in the ns-3 directory, after a build with --coverage")
    module = os.path.realpath(os.path.join("contrib", "quantum"))
    lines, functions = read_counters(objects, module)
    if not lines:
        sys.exit("No counters found: build with --coverage and run the tests first")

    rows = []
    for name in lines:
        n_lines = len(lines[name])
        n_run = sum(1 for count in lines[name].values() if count > 0)
        if n_lines:
            rows.append((100.0 * n_run / n_lines, name, n_run, n_lines))
    for percent, name, n_run, n_lines in sorted(rows):
        print(f"{percent:6.1f}%  {n_run:4d} of {n_lines:4d} lines  {name}")
    total = sum(row[3] for row in rows)
    run = sum(row[2] for row in rows)
    n_functions = sum(len(counts) for counts in functions.values())
    n_called = sum(1 for counts in functions.values() for count in counts.values() if count > 0)
    print(
        f"Total: {run} of {total} lines ({100.0 * run / total:.1f}%), "
        f"{n_called} of {n_functions} functions ({100.0 * n_called / n_functions:.1f}%)"
    )
    if args.uncovered:
        print("Functions that never ran:")
        for name in sorted(functions):
            for label, count in sorted(functions[name].items()):
                if count == 0:
                    print(f"  {name}: {label}")


if __name__ == "__main__":
    main()
