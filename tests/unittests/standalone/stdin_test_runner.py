#!/usr/bin/env python3

import subprocess
import sys
from pathlib import Path

with open(Path(__file__).parent / "stdin_test_input.txt") as stdin:
    result = subprocess.run(
        [sys.argv[1]], check=False, stdin=stdin, capture_output=True, text=True
    )
if result.returncode != 0:
    sys.exit(
        f"exit code {result.returncode}\nstdout:\n{result.stdout}\nstderr:\n{result.stderr}"
    )
