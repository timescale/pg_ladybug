#!/usr/bin/env python3
"""Run one check on its test file and compare the reported lines.

Usage: run_test.py <clang-tidy> <plugin> <test file>

The check name is the test file name without the extension. A line that
must be reported ends with a comment "expect: <check name>". The test
fails if clang-tidy reports other lines, misses an expected line, or
reports any other diagnostic.
"""

import re
import subprocess
import sys
from pathlib import Path


def main():
    clang_tidy, plugin, test_file = sys.argv[1:4]
    path = Path(test_file).resolve()
    check = path.stem

    source = path.read_text().splitlines()
    expected = set()
    for lineno, line in enumerate(source, start=1):
        if f"expect: {check}" in line:
            expected.add(lineno)

    result = subprocess.run(
        [clang_tidy, f"--load={plugin}", f"--checks=-*,{check}", str(path), "--"],
        capture_output=True,
        text=True,
    )
    output = result.stdout + result.stderr

    diagnostic = re.compile(
        r"^(?P<file>.+?):(?P<line>\d+):\d+: (?:error|warning): (?P<message>.*) \[(?P<check>[^\]]+)\]$"
    )
    reported = {}
    other = []
    for line in output.splitlines():
        match = diagnostic.match(line)
        if not match:
            continue
        if Path(match["file"]).resolve() == path and match["check"] == check:
            reported[int(match["line"])] = match["message"]
        else:
            other.append(line)

    failed = False
    for lineno in sorted(expected - reported.keys()):
        print(f"{path.name}:{lineno}: expected {check}, not reported")
        print(f"    {source[lineno - 1].strip()}")
        failed = True
    for lineno in sorted(reported.keys() - expected):
        print(f"{path.name}:{lineno}: reported, not expected: {reported[lineno]}")
        print(f"    {source[lineno - 1].strip()}")
        failed = True
    for line in other:
        print(f"unexpected diagnostic: {line}")
        failed = True
    if not expected and not reported:
        print(f"{path.name}: no expect: lines and nothing reported")
        failed = True

    if failed:
        # Without any finding, clang-tidy itself failed, e.g. to load the plugin
        if not reported and not other:
            print("clang-tidy output:")
            print(output)
        return 1
    print(f"{path.name}: {len(expected)} expected lines reported")
    return 0


if __name__ == "__main__":
    sys.exit(main())
