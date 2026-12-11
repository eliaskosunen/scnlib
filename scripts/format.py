#!/usr/bin/env python3

# Copyright 2017 Elias Kosunen
# SPDX-License-Identifier: Apache-2.0

import difflib
import fnmatch
import os
import shutil
import subprocess
import sys
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

# Keep the versions in sync with scripts/format-requirements.txt
EXPECTED_VERSIONS = {
    "clang-format": "22.1.8",
    "ruff": "0.17.0",
    "gersemi": "0.29.2",
    "shfmt": "v3.14.1",
}

# Vendored third-party files, kept as-is to stay diffable against upstream
EXCLUDED_PATTERN = "cmake/icm_*.cmake"

VENV_BIN = Path(__file__).resolve().parent.parent / ".venv"
VENV_BIN /= "Scripts" if os.name == "nt" else "bin"


def formatter_command(tool, executable, path):
    if tool == "clang-format":
        return [executable, f"--assume-filename={path}"]
    if tool == "ruff":
        return [executable, "format", "--stdin-filename", path]
    if tool == "gersemi":
        return [executable, "--stdin-filepath", path, "--warnings-as-errors", "-"]
    return [executable, "--filename", path]


def tool_for_path(path):
    if fnmatch.fnmatchcase(path, EXCLUDED_PATTERN):
        return None
    name = path.rsplit("/", 1)[-1]
    if name == "CMakeLists.txt" or name.endswith(".cmake"):
        return "gersemi"
    if name.endswith((".cpp", ".h", ".cppm")):
        return "clang-format"
    if name.endswith(".py"):
        return "ruff"
    if name.endswith(".sh"):
        return "shfmt"
    return None


def run_git(*arguments):
    result = subprocess.run(["git", *arguments], capture_output=True, check=False)
    if result.returncode != 0:
        sys.exit(f"git {' '.join(arguments)} failed:\n{result.stderr.decode()}")
    return result.stdout


def selected_paths(args):
    if args.all:
        output = run_git("ls-files", "-z")
    elif args.changed:
        output = run_git("diff", "HEAD", "--name-only", "-z", "--diff-filter=ACMR")
        output += run_git("ls-files", "--others", "--exclude-standard", "-z")
    elif args.rev is None:
        output = run_git("diff", "--cached", "--name-only", "-z", "--diff-filter=ACMR")
    else:
        revision = args.rev if ".." in args.rev else f"{args.rev}^!"
        output = run_git("diff", "--name-only", "-z", "--diff-filter=ACMR", revision)
    paths = output.decode(errors="surrogateescape").split("\0")
    return sorted({path for path in paths if path and tool_for_path(path)})


def find_tool(tool):
    # Look in the repository's virtual environment first, so that the pinned
    # formatter versions are used even when the commit hook runs without the
    # environment activated, or with another one.
    executable = shutil.which(tool, path=VENV_BIN) or shutil.which(tool)
    expected = EXPECTED_VERSIONS[tool]
    if executable is None:
        sys.exit(f"{tool} {expected} not found, see scripts/format-requirements.txt")
    version = subprocess.run(
        [executable, "--version"], capture_output=True, text=True, check=False
    ).stdout
    if expected not in version:
        sys.exit(f"{tool} {expected} needed, found {version.strip()} ({executable})")
    return executable


def format_file(path, executables, from_index):
    if from_index:
        content = run_git("show", f":{path}")
    elif os.path.isfile(path):
        content = Path(path).read_bytes()
    else:
        return None
    tool = tool_for_path(path)
    result = subprocess.run(
        formatter_command(tool, executables[tool], path),
        input=content,
        capture_output=True,
        check=False,
    )
    return content, result


def main():
    parser = ArgumentParser(
        description="Checks or fixes the formatting of C++, Python, CMake, and shell files.",
    )
    parser.add_argument(
        "--check", action="store_true", help="print diffs instead of writing files"
    )
    parser.add_argument("--all", action="store_true", help="process all tracked files")
    parser.add_argument(
        "--changed",
        action="store_true",
        help="process files with uncommitted changes, staged or not, and untracked files",
    )
    parser.add_argument(
        "rev",
        nargs="?",
        help="process files changed by a commit, or in a range (A..B) "
        "(default: staged files)",
    )
    args = parser.parse_args()
    if [args.all, args.changed, args.rev is not None].count(True) > 1:
        parser.error("--all, --changed and REV are mutually exclusive")

    os.chdir(run_git("rev-parse", "--show-toplevel").decode().strip())

    paths = selected_paths(args)
    executables = {tool: find_tool(tool) for tool in set(map(tool_for_path, paths))}
    # A check without a revision (the commit hook) reads the staged content,
    # because that is what the commit would contain, and it may differ
    # from the working tree.
    from_index = args.check and not (args.all or args.changed) and args.rev is None
    with ThreadPoolExecutor() as pool:
        outcomes = pool.map(
            lambda path: format_file(path, executables, from_index), paths
        )

    failed = False
    for path, outcome in zip(paths, outcomes):
        if outcome is None:
            continue
        content, result = outcome
        if result.returncode != 0:
            failed = True
            print(f"error: {path}\n{result.stderr.decode()}", file=sys.stderr)
        elif result.stdout != content:
            if args.check:
                failed = True
                print(
                    "".join(
                        difflib.unified_diff(
                            content.decode().splitlines(keepends=True),
                            result.stdout.decode().splitlines(keepends=True),
                            fromfile=f"a/{path}",
                            tofile=f"b/{path}",
                        )
                    ),
                    end="",
                )
            else:
                Path(path).write_bytes(result.stdout)
                print(f"reformatted: {path}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
