#!/usr/bin/env python3

import shutil
import subprocess
import sys

directory = sys.argv[1]


def check(number, stdin_text, expected):
    executable = shutil.which(f"scn_example_{number}", path=directory)
    # Both with and without a trailing newline
    for text in (stdin_text, stdin_text + "\n"):
        result = subprocess.run(
            [executable], check=False, input=text, capture_output=True, text=True
        )
        if result.returncode != 0 or result.stdout != expected:
            sys.exit(
                f"example {number} failed ({result.returncode}):\n{result.stdout}\n"
                f"expected:\n{expected}\n{result.stderr}"
            )


check(1, "42", "What's your favorite number? 42, interesting\n")
check(1, "foo", "What's your favorite number? Well, never mind then.\n")

check(2, "John Doe", "Input your full name:\nHello, John Doe")

check(
    3,
    "",
    """1
2
3
4
5
6
7
8
9
11
22
33
44
55
66
77
88
99
111
222
333
444
555
666
777
888
999
""",
)

check(4, "", "[{1: 2, 3: 4}, {5: 6}]")

check(5, "123 456", "Write two integers:\nTwo integers: `123` `456`\n")
check(
    5, "123 abc", "Write two integers:\nFirst integer: `123`, rest of the line: ` abc`"
)
check(5, "abc def", "Write two integers:\nEntire line: `abc def`")
