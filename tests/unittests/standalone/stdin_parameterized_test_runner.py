#!/usr/bin/env python3

import subprocess
import sys

executable = sys.argv[1]
# The type and method numbers are the arguments of stdin_parameterized_test.cpp
types = {"string": "0", "int": "1"}
# The ways to scan from stdin: scn::input, scan_file, FILE*, scan_istream
methods = range(4)

# type, format, input, scan succeeds, parsed value, leftover line
cases = [
    ("string", "{}", "Hello!", True, "Hello!", ""),
    ("string", "{}", "é", True, "é", ""),
    ("int", "{}", "123", True, "123", ""),
    ("int", "{}", "foo", False, "", "foo"),
    ("int", "{}", "123foo", True, "123", "foo"),
]


def decode(line):
    return bytes.fromhex(line).decode()


failed = False
for number, (kind, format_string, text, succeeds, parsed, leftovers) in enumerate(
    cases
):
    for method in methods:
        result = subprocess.run(
            [executable, types[kind], str(method), format_string],
            check=False,
            input=text,
            capture_output=True,
            encoding="utf-8",
        )
        actual = (result.returncode, *map(decode, result.stdout.splitlines()))
        expected = (0 if succeeds else 1, parsed, leftovers)
        if actual != expected:
            failed = True
            print(
                f"case {number}, method {method}: expected {expected}, got {actual}, stderr:\n{result.stderr}"
            )
sys.exit(failed)
