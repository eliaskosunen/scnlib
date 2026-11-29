#!/usr/bin/env python3

# Copyright 2017 Elias Kosunen
# SPDX-License-Identifier: Apache-2.0

# This file is adapted from a similar script from toml++:
# https://github.com/marzer/tomlplusplus/blob/master/tools/version.py
# Copyright (c) Mark Gillard <mark.gillard@outlook.com.au>
# toml++ is licensed under the MIT license

import re
import sys
from argparse import ArgumentParser
from pathlib import Path


def main():
    parser = ArgumentParser(
        description="Sets the project version in all the necessary places.",
    )
    parser.add_argument("version", help="the new version, e.g., 4.1.0 or v4.1.0")
    arguments = parser.parse_args()

    match = re.fullmatch(r"v?([0-9]+)[.]([0-9]+)[.]([0-9]+)", arguments.version.strip())
    if not match:
        sys.exit(f"Couldn't parse version triplet from '{arguments.version}'")
    major, minor, patch = map(int, match.groups())
    version = f"{major}.{minor}.{patch}"

    substitutions = {
        "CMakeLists.txt": [
            (
                r"\b((?<!cmake_minimum_required\()VERSION\s+)[0-9]+[.][0-9]+[.][0-9]+\b",
                rf"\g<1>{version}",
            ),
            (
                r"(SOVERSION\s+)[0-9]+[.][0-9]+[.][0-9]+\b",
                rf"\g<1>{version}",
            ),
        ],
        "include/scn/macros.h": [
            (
                r"(#\s*define\s+SCN_VERSION\s+)SCN_COMPILER\(\s*[0-9]+\s*,\s*[0-9]+\s*,\s*[0-9]+\s*\)",
                rf"\g<1>SCN_COMPILER({major}, {minor}, {patch})",
            ),
        ],
        "docs/pages/mainpage.md": [
            (
                r"(GIT_TAG\s+)(?:v\s*)?[0-9]+[.][0-9]+[.][0-9]+\b",
                rf"\g<1>v{version}",
            ),
            (
                r"(documentation is for version\s+)[0-9]+[.][0-9]+\b",
                rf"\g<1>{major}.{minor}",
            ),
        ],
    }

    # Read and substitute everything before writing, so that a pattern that
    # doesn't match leaves all the files unchanged.
    root = Path(__file__).parent.parent
    texts = {}
    for file, patterns in substitutions.items():
        text = (root / file).read_text(encoding="utf-8")
        for pattern, replacement in patterns:
            text, count = re.subn(pattern, replacement, text)
            if count == 0:
                sys.exit(f"{file}: pattern didn't match anything: {pattern}")
        texts[file] = text
    for file, text in texts.items():
        (root / file).write_text(text, encoding="utf-8", newline="\n")

    print("Remember to also:")
    print(" - Add an entry to CHANGELOG.md")
    print(" - Update definition of SCN_BEGIN_NAMESPACE, if necessary")


if __name__ == "__main__":
    main()
