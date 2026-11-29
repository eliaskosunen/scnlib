#!/usr/bin/env python3

# Copyright 2017 Elias Kosunen
# SPDX-License-Identifier: Apache-2.0

"""Build, run, and render the scnlib benchmarks.

`all` builds the benchmarks with each compiler, runs them, adds the results to
the JSON file, and renders it. `render` only renders the JSON file: it prints
Markdown tables to stdout, and writes the charts.

Typical usage (from the repository root):

  # Quick check, a few seconds of measurement per benchmark binary
  scripts/benchmark.py all --compilers clang --repetitions 2 --min-time 0.01 \\
      --filter 'scan_int_.*<int>' --what runtime --output-dir /tmp/charts \\
      --json /tmp/charts/results.json

  # The full measurement, on a quiet machine
  scripts/benchmark.py all --cpu 3

  # Re-render from the saved results without building or running anything
  scripts/benchmark.py render --json build/benchmark-results.json

Without --output-dir, render overwrites the charts that the README links to:
benchmark/runtime/results/{int,float,string}.png and
benchmark/binarysize/graph-{debug,minsizerel,release}.png.

Requirements: CMake, Ninja, git, GNU /usr/bin/time, size (binutils), taskset
for --cpu, and matplotlib (pip install -r scripts/benchmark-requirements.txt).

The script doesn't change the CPU frequency governor: set it to "performance"
and disable boost before a real measurement.
"""

import argparse
import datetime
import json
import math
import os
import platform
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

import matplotlib
import matplotlib.pyplot as plt
from matplotlib.patches import Patch
from matplotlib.ticker import FuncFormatter, NullLocator

REPO = Path(__file__).resolve().parent.parent
BUILD = REPO / "build"
MARCH = "-march=x86-64-v3"
BUILDTIME_REPETITIONS = 3

COMPILERS = {"clang": "clang++", "gcc": "g++"}
COMPILER_NAMES = {"clang": "Clang", "gcc": "GCC"}
STAGES = ("runtime", "binarysize", "buildtime")
STAGE_TITLES = {
    "runtime": "Run-time",
    "binarysize": "Executable size",
    "buildtime": "Build time",
}

RUNTIME_BINARIES = (
    "basic/scn_basic_bench",
    "integer/scn_int_bench",
    "float/scn_float_bench",
    "string/scn_string_bench",
    "file_stream/scn_file_stream_bench",
    "range/scn_range_bench",
)

# Build types of the binary size benchmark, in the order of the README sections.
# Each entry has the CMake build type, the section heading, and the compiler
# flags shown in the footer of the chart.
BUILD_TYPES = {
    "release": (
        "Release",
        "Release build (`-O3 -DNDEBUG` + LTO)",
        "-O3 -DNDEBUG + LTO",
    ),
    "minsizerel": (
        "MinSizeRel",
        "Minimized (MinSizeRel) build (`-Os -DNDEBUG` + LTO)",
        "-Os -DNDEBUG + LTO",
    ),
    "debug": ("Debug", "Debug build (`-g -O0`)", "-g"),
}
BUILDTIME_FLAGS = {"debug": ["-g"], "release": ["-O3", "-DNDEBUG"]}

# The ways of reading input that the binary size and build time benchmarks
# compare. Each entry has the label in the binary size tables, the label in the
# build time tables, the source file in benchmark/buildtime, and the
# libraries to link.
METHODS = {
    "control": ("empty", "empty", "empty.cpp", []),
    "scanf": ("`std::scanf`", "`scanf`", "cstdio.cpp", []),
    "iostream": ("`std::istream`", "`<iostream>`", "iostream.cpp", []),
    "scnlib": ("`scn::input`", "`scn::input`", "scnlib.cpp", ["-lscn"]),
}

# Each library has the same color in every chart.
LIBRARY_COLORS = {
    "scnlib": "#2a78d6",
    "scanf": "#eb6834",
    "iostream": "#1baf7a",
    "strtol": "#eda100",
    "charconv": "#e87ba4",
    "fastfloat": "#008300",
    "control": "#898781",
}
LIBRARY_NAMES = {
    "scnlib": "scnlib",
    "scanf": "sscanf",
    "iostream": "std::stringstream",
    "strtol": "strtol, strtod",
    "charconv": "std::from_chars",
    "fastfloat": "fast_float::from_chars",
}

SURFACE = "#fcfcfb"
INK_PRIMARY = "#0b0b0b"
INK_SECONDARY = "#52514e"
INK_MUTED = "#898781"
GRID = "#e1e0d9"
AXIS = "#c3c2b7"

matplotlib.use("Agg")
plt.rcParams.update(
    {
        "figure.facecolor": SURFACE,
        "axes.facecolor": SURFACE,
        "savefig.facecolor": SURFACE,
        "font.family": "sans-serif",
        "font.size": 9,
        "text.color": INK_SECONDARY,
        "axes.labelcolor": INK_SECONDARY,
        "axes.edgecolor": AXIS,
        "xtick.color": INK_MUTED,
        "ytick.color": INK_SECONDARY,
        "axes.spines.top": False,
        "axes.spines.right": False,
        "axes.spines.left": False,
        "axes.axisbelow": True,
        "axes.grid": True,
        "axes.grid.axis": "x",
        "grid.color": GRID,
        "grid.linewidth": 0.8,
        "grid.linestyle": "-",
        "figure.dpi": 110,
    }
)


def log(message):
    print(message, file=sys.stderr, flush=True)


def fail(message):
    log(f"error: {message}")
    sys.exit(1)


def output(*command):
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout


# Building


def cmake(compiler, build_dir, build_type, options, targets):
    configure = [
        "cmake",
        "-S",
        REPO,
        "-B",
        build_dir,
        "-G",
        "Ninja",
        f"-DCMAKE_BUILD_TYPE={build_type}",
        f"-DCMAKE_CXX_COMPILER={COMPILERS[compiler]}",
        f"-DCMAKE_CXX_FLAGS={MARCH}",
        "-DSCN_TESTS=OFF",
        "-DSCN_EXAMPLES=OFF",
        "-DSCN_DOCS=OFF",
        *(f"-D{name}={value}" for name, value in options.items()),
    ]
    for command in (configure, ["cmake", "--build", build_dir, "--target", *targets]):
        log("+ " + " ".join(map(str, command)))
        # The output of CMake goes to stderr, so that the Markdown tables are
        # the only thing on stdout.
        subprocess.run(command, stdout=sys.stderr, check=True)


def build(args):
    for compiler in args.compilers:
        if "runtime" in args.what:
            cmake(
                compiler,
                BUILD / f"bench-{compiler}",
                "Release",
                {
                    # The range benchmarks need it for std::generator
                    "CMAKE_CXX_STANDARD": "23",
                    "CMAKE_INTERPROCEDURAL_OPTIMIZATION": "ON",
                    "SCN_BENCHMARKS": "ON",
                    "SCN_BENCHMARKS_BINARYSIZE": "OFF",
                },
                [Path(binary).name for binary in RUNTIME_BINARIES],
            )
        # The build time benchmark compiles a program against the library and
        # the generated headers in the Debug and Release binary size build
        # directories, so those are built for it even without `binarysize`.
        for build_type, (cmake_type, _, _) in BUILD_TYPES.items():
            if "binarysize" in args.what or (
                "buildtime" in args.what and build_type in BUILDTIME_FLAGS
            ):
                cmake(
                    compiler,
                    BUILD / f"bench-{compiler}-{build_type}",
                    cmake_type,
                    {
                        "BUILD_SHARED_LIBS": "ON",
                        "CMAKE_INTERPROCEDURAL_OPTIMIZATION": (
                            "OFF" if build_type == "debug" else "ON"
                        ),
                        "SCN_BENCHMARKS": "OFF",
                        "SCN_BENCHMARKS_BINARYSIZE": "ON",
                    },
                    [f"scn_benchmark_binarysize_{test}" for test in METHODS],
                )


# Running


def collect_metadata(args, compiler):
    cpuinfo = Path("/proc/cpuinfo").read_text().splitlines()
    return {
        "date": datetime.datetime.now().astimezone().isoformat(timespec="seconds"),
        "commit": output("git", "-C", REPO, "rev-parse", "--short=8", "HEAD").strip(),
        "dirty": bool(output("git", "-C", REPO, "status", "--porcelain").strip()),
        "cpu_model": next(
            line.split(":", 1)[1].strip()
            for line in cpuinfo
            if line.startswith("model name")
        ),
        "os": platform.freedesktop_os_release()["PRETTY_NAME"],
        "kernel": platform.release(),
        "pinned_cpu": args.cpu,
        "compiler_version": re.search(
            r"\d+\.\d+\.\d+", output(COMPILERS[compiler], "--version")
        ).group(0),
    }


def run_runtime(args, compiler, pin):
    benchmarks = {}
    for binary in RUNTIME_BINARIES:
        executable = BUILD / f"bench-{compiler}" / "benchmark" / "runtime" / binary
        command = [
            *pin,
            executable,
            "--benchmark_format=json",
            "--benchmark_time_unit=ns",
            f"--benchmark_repetitions={args.repetitions}",
            "--benchmark_enable_random_interleaving=true",
            f"--benchmark_min_time={args.min_time}s",
        ]
        if args.filter:
            command.append(f"--benchmark_filter={args.filter}")
        log("+ " + " ".join(map(str, command)))
        # Run in the directory of the binary, because the string benchmarks read
        # their input files from the working directory.
        process = subprocess.run(
            command,
            cwd=executable.parent,
            stdout=subprocess.PIPE,
            text=True,
            check=True,
        )
        # A --filter that matches no benchmark of this binary makes it print
        # nothing, which isn't valid JSON.
        if not process.stdout.strip():
            continue
        for entry in json.loads(process.stdout)["benchmarks"]:
            if entry["run_type"] == "iteration" and not entry.get("error_occurred"):
                benchmarks.setdefault(entry["name"], []).append(entry["cpu_time"])
    return benchmarks


def run_binarysize(compiler, build_type):
    build_dir = BUILD / f"bench-{compiler}-{build_type}"
    tests = {}
    for test in METHODS:
        path = build_dir / "benchmark/binarysize" / f"scn_benchmark_binarysize_{test}"
        # The first line is the header. The first two columns of the second line
        # are the sizes of the text and data sections, which together are the
        # size of the executable that is counted.
        sizes = output("size", "--format=berkeley", path).splitlines()[1].split()
        tests[test] = int(sizes[0]) + int(sizes[1])
    library = min(build_dir.glob("libscn.so*"))
    return {"library_bytes": library.stat().st_size, "tests": tests}


def run_buildtime_once(compiler, build_type, test, pin, executable):
    _, _, source, libraries = METHODS[test]
    build_dir = BUILD / f"bench-{compiler}-{build_type}"
    # No -std or -march, so that the compiler's default standard and target are
    # what is measured.
    command = [
        *pin,
        "/usr/bin/time",
        "-f",
        "%U %S %M",
        COMPILERS[compiler],
        f"-I{REPO / 'include'}",
        f"-I{build_dir / 'include'}",
        f"-L{build_dir}",
        REPO / "benchmark" / "buildtime" / source,
        "-w",
        *BUILDTIME_FLAGS[build_type],
        "-o",
        executable,
        *libraries,
    ]
    # With ccache, the compilation would be a cache lookup, not the compiler's
    # work that is being timed.
    environment = {**os.environ, "CCACHE_DISABLE": "1"}
    process = subprocess.run(
        command, env=environment, capture_output=True, text=True, check=False
    )
    if process.returncode != 0:
        fail(f"Compilation failed: {' '.join(map(str, command))}\n{process.stderr}")
    user, system, max_rss_kib = process.stderr.split()[-3:]
    return float(user) + float(system), int(max_rss_kib) / 1024


def run_buildtime(compiler, build_type, pin):
    methods = {}
    with tempfile.TemporaryDirectory() as temporary:
        executable = Path(temporary) / "a.out"
        for test in METHODS:
            log(f"build time: {compiler} {build_type} {test}")
            samples = [
                run_buildtime_once(compiler, build_type, test, pin, executable)
                for _ in range(BUILDTIME_REPETITIONS)
            ]
            methods[test] = {
                "cpu_s": [cpu for cpu, _ in samples],
                "max_rss_mib": [rss for _, rss in samples],
            }
    return methods


def run(args):
    path = REPO / args.json
    # Start from the saved results, so that the benchmarks, stages and compilers
    # that aren't run this time keep their earlier results.
    results = json.loads(path.read_text()) if path.exists() else {}
    pin = ["taskset", "-c", str(args.cpu)] if args.cpu is not None else []
    path.parent.mkdir(parents=True, exist_ok=True)
    for compiler in args.compilers:
        for stage in args.what:
            if stage == "runtime":
                result = run_runtime(args, compiler, pin)
            elif stage == "binarysize":
                result = {t: run_binarysize(compiler, t) for t in BUILD_TYPES}
            else:
                result = {t: run_buildtime(compiler, t, pin) for t in BUILDTIME_FLAGS}
            if stage == "runtime" and args.filter:
                # With --filter, only the matching benchmarks were run.
                # Add them to the earlier results of this compiler
                # instead of replacing those.
                result = {**results.get(stage, {}).get(compiler, {}), **result}
            results.setdefault(stage, {})[compiler] = result
            results.setdefault("metadata", {}).setdefault(stage, {})[compiler] = (
                collect_metadata(args, compiler)
            )
            path.write_text(json.dumps(results, indent=2) + "\n")
            log(f"Wrote {path}")


# Rendering: tables


def format_number(value):
    if value is None:
        return "-"
    if value >= 100:
        return f"{value:.0f}"
    return f"{value:#.3g}"


def format_kib(kib):
    kib = round(kib, 1)
    return str(int(kib)) if kib >= 100 else f"{kib:.1f}"


def format_mib(size_bytes):
    return f"{size_bytes / 2**20:.1f} MiB"


def markdown_table(headers, rows):
    """Return a Markdown table, with the first column left-aligned and the others
    right-aligned."""
    table = [headers, *rows]
    widths = [max(len(row[i]) for row in table) for i in range(len(headers))]

    def line(row):
        cells = [row[0].ljust(widths[0])]
        cells += [cell.rjust(width) for cell, width in zip(row[1:], widths[1:])]
        return "| " + " | ".join(cells) + " |"

    separator = [":" + "-" * (widths[0] + 1)]
    separator += ["-" * (width + 1) + ":" for width in widths[1:]]
    return "\n".join([line(headers), "|" + "|".join(separator) + "|", *map(line, rows)])


def compiler_title(results, stage, compiler):
    version = results["metadata"][stage][compiler]["compiler_version"]
    return f"{COMPILER_NAMES[compiler]} {version}"


# Rows of the run-time tables. Each row has the label in the table, the library
# (which sets the color in the charts), and the name of the benchmark.
# The name is a pattern, formatted with each kind of the section (e.g.,
# "single" and "repeated"). A benchmark missing from the results shows as "-".
SINGLE_AND_REPEATED = ("single", "repeated")
INT_ROWS = [
    ("`scn::scan`", "scnlib", "scan_int_{kind}_scn<int>"),
    ("`scn::scan_value`", "scnlib", "scan_int_{kind}_scn_value<int>"),
    ("`scn::scan_int`", "scnlib", "scan_int_{kind}_scn_int<int>"),
    (
        "`scn::scan_int_exhaustive_valid`",
        "scnlib",
        "scan_int_{kind}_scn_int_exhaustive_valid<int>",
    ),
    ("`scn::scan` with `{:d}`", "scnlib", "scan_int_{kind}_scn_decimal<int>"),
    ("`std::stringstream`", "iostream", "scan_int_{kind}_sstream<int>"),
    ("`sscanf`", "scanf", "scan_int_{kind}_scanf<int>"),
    ("`strtol`", "strtol", "scan_int_{kind}_strtol<int>"),
    ("`std::from_chars`", "charconv", "scan_int_{kind}_charconv<int>"),
    ("`fast_float::from_chars`", "fastfloat", "scan_int_{kind}_fastfloat<int>"),
]
FLOAT_ROWS = [
    ("`scn::scan`", "scnlib", "scan_float_{kind}_scn<double>"),
    ("`scn::scan_value`", "scnlib", "scan_float_{kind}_scn_value<double>"),
    ("`std::stringstream`", "iostream", "scan_float_{kind}_sstream<double>"),
    ("`sscanf`", "scanf", "scan_float_{kind}_scanf<double>"),
    ("`strtod`", "strtol", "scan_float_{kind}_strtod<double>"),
    ("`std::from_chars`", "charconv", "scan_float_{kind}_charconv<double>"),
    ("`fast_float::from_chars`", "fastfloat", "scan_float_{kind}_fastfloat<double>"),
]
STRING_ROWS = [
    (
        "`scn::scan<string>`",
        "scnlib",
        "bench_string_scn<char, std::string, {kind}_tag>",
    ),
    (
        "`scn::scan<string_view>`",
        "scnlib",
        "bench_string_scn<char, std::string_view, {kind}_tag>",
    ),
    (
        "`scn::scan_value<string>`",
        "scnlib",
        "bench_string_scn_value<char, std::string, {kind}_tag>",
    ),
    (
        "`scn::scan_value<string_view>`",
        "scnlib",
        "bench_string_scn_value<char, std::string_view, {kind}_tag>",
    ),
    ("`std::stringstream`", "iostream", "bench_string_sstream<char, {kind}_tag>"),
    ("`sscanf`", "scanf", "bench_string_scanf<char, {kind}_tag>"),
]
BASIC_ROWS = [
    ("`scn::scan`", "scnlib", "bench_basic_scn"),
    ("`scn::scan` with options", "scnlib", "bench_basic_scn_withoptions"),
    ("`scn::scan` with locale", "scnlib", "bench_basic_scn_withlocale"),
    ("`scn::scan` localized", "scnlib", "bench_basic_scn_localized"),
    ("`scn::scan_value`", "scnlib", "bench_basic_scn_value"),
    ("`std::stringstream`", "iostream", "bench_basic_sstream"),
    ("`sscanf`", "scanf", "bench_basic_scanf"),
    ("`strtol`", "strtol", "bench_basic_strtol"),
]
FILE_STREAM_ROWS = [
    ("`fscanf`", "scanf", "bench_file_fscanf<{kind}>"),
    ("`scn::scan` from `FILE*`", "scnlib", "bench_file_scn_cfile<{kind}>"),
    ("`scn::scan_file`", "scnlib", "bench_file_scn_scan_file<{kind}>"),
    ("`scn::scan_file`, 4 values", "scnlib", "bench_file_scn_scan_file<{kind}, 4>"),
    ("`std::ifstream`", "iostream", "bench_stream_extract<{kind}, std::ifstream>"),
    (
        "`std::istringstream`",
        "iostream",
        "bench_stream_extract<{kind}, std::istringstream>",
    ),
    (
        "`scn::scan` from `std::istringstream`",
        "scnlib",
        "bench_stream_scn_istringstream<{kind}>",
    ),
    (
        "`scn::scan_istream` on `std::ifstream`",
        "scnlib",
        "bench_stream_scn_scan_istream<{kind}, std::ifstream>",
    ),
    (
        "`scn::scan_istream` on `std::ifstream`, 4 values",
        "scnlib",
        "bench_stream_scn_scan_istream<{kind}, std::ifstream, 4>",
    ),
    (
        "`scn::scan_istream` on `std::istringstream`",
        "scnlib",
        "bench_stream_scn_scan_istream<{kind}, std::istringstream>",
    ),
]
RANGE_ROWS = [
    ("`std::string_view`", "scnlib", "bench_values<{kind}, string_view_source>"),
    ("`std::list<char>`", "scnlib", "bench_values<{kind}, list_source>"),
    ("`std::list<char>`, 4 values", "scnlib", "bench_values<{kind}, list_source, 4>"),
    ("`std::deque<char>`", "scnlib", "bench_values<{kind}, deque_source>"),
    ("`views::to_input`", "scnlib", "bench_values<{kind}, to_input_source>"),
    (
        "`views::to_input`, 4 values",
        "scnlib",
        "bench_values<{kind}, to_input_source, 4>",
    ),
    ("`std::views::filter`", "scnlib", "bench_values<{kind}, filter_source>"),
    ("`std::ranges::istream_view`", "scnlib", "bench_values<{kind}, istream_source>"),
    ("`std::generator`", "scnlib", "bench_values<{kind}, generator_source>"),
]
RANGE_REST_ROWS = [
    ("`views::to_input`", "scnlib", "bench_iterate_rest<to_input_source>"),
    ("`std::ranges::istream_view`", "scnlib", "bench_iterate_rest<istream_source>"),
    ("`std::generator`", "scnlib", "bench_iterate_rest<generator_source>"),
]

VALUE_TYPES = ("int", "std::string")
VALUE_TYPE_TITLES = ("`int`", "`std::string`")
RUNTIME_SECTIONS = [
    {
        "title": "Integer parsing (`int`)",
        "rows": INT_ROWS,
        "kinds": SINGLE_AND_REPEATED,
        "kind_titles": ('Test 1 `"single"`', 'Test 2 `"repeated"`'),
        "average": True,
        "chart": "benchmark/runtime/results/int.png",
        "log": True,
    },
    {
        "title": "Floating-point number parsing (`double`)",
        "rows": FLOAT_ROWS,
        "kinds": SINGLE_AND_REPEATED,
        "kind_titles": ('Test 1 `"single"`', 'Test 2 `"repeated"`'),
        "average": True,
        "chart": "benchmark/runtime/results/float.png",
        "log": True,
    },
    {
        "title": 'String "word" (whitespace-separated character sequence) parsing'
        " (`string` and `string_view`)",
        "rows": STRING_ROWS,
        "kinds": ("lipsum", "unicode"),
        "kind_titles": ("Lorem Ipsum text", "Unicode text"),
        "chart": "benchmark/runtime/results/string.png",
        "log": False,
    },
    {
        "title": "Basic `scn::scan` options",
        "rows": BASIC_ROWS,
        "kinds": ("",),
        "kind_titles": ("Time",),
    },
    {
        "title": "Files and streams",
        "rows": FILE_STREAM_ROWS,
        "kinds": VALUE_TYPES,
        "kind_titles": VALUE_TYPE_TITLES,
    },
    {
        "title": "Ranges",
        "rows": RANGE_ROWS,
        "kinds": VALUE_TYPES,
        "kind_titles": VALUE_TYPE_TITLES,
    },
    {
        "title": "Ranges, iterating the rest of the input after scanning an `int`",
        "rows": RANGE_REST_ROWS,
        "kinds": ("",),
        "kind_titles": ("Time",),
    },
]


def medians(benchmarks, row, kinds):
    names = [row[2].format(kind=kind) for kind in kinds]
    return [
        statistics.median(benchmarks[name]) if name in benchmarks else None
        for name in names
    ]


def has_values(benchmarks, section):
    return any(
        value is not None
        for row in section["rows"]
        for value in medians(benchmarks, row, section["kinds"])
    )


def render_runtime_tables(results):
    print("### Run-time performance\n")
    print("All times are in nanoseconds of CPU time (median). Lower is better.\n")
    for compiler, benchmarks in results["runtime"].items():
        for section in RUNTIME_SECTIONS:
            if not has_values(benchmarks, section):
                continue
            print(
                f"#### {section['title']}: {compiler_title(results, 'runtime', compiler)}\n"
            )
            headers = ["Test", *section["kind_titles"]]
            if section.get("average"):
                headers.append("Test average")
            rows = []
            for row in section["rows"]:
                values = medians(benchmarks, row, section["kinds"])
                cells = [format_number(value) for value in values]
                if section.get("average"):
                    present = [value for value in values if value is not None]
                    average = sum(present) / len(present) if present else None
                    cells.append(format_number(average))
                rows.append([row[0], *cells])
            print(markdown_table(headers, rows))
            print()


def render_binarysize_tables(results):
    print("### Executable size\n")
    print(
        'All sizes are in kibibytes (KiB). "Code + data" is the size of the '
        "`text` and `data` sections of the executable, as reported by `size`: "
        "the machine code and the read-only and initialized data. Debug "
        "information and symbol tables are not included, and neither is `bss`, "
        "which takes no space in the file. Lower is better.\n"
    )
    for build_type, (_, heading, _) in BUILD_TYPES.items():
        for compiler, by_type in results["binarysize"].items():
            data = by_type[build_type]
            print(
                f"#### {heading}: {compiler_title(results, 'binarysize', compiler)}\n"
            )
            print(
                "Size of `scnlib` shared library (`.so`): "
                f"{format_mib(data['library_bytes'])}\n"
            )
            rows = [
                [label, format_kib(data["tests"][test] / 1024)]
                for test, (label, _, _, _) in METHODS.items()
            ]
            print(markdown_table(["Method", "Code + data"], rows))
            print()


def render_buildtime_tables(results):
    print("### Build time\n")
    for compiler, by_type in results["buildtime"].items():
        title = compiler_title(results, "buildtime", compiler)
        for key, heading, note in (
            ("cpu_s", "CPU time", "seconds of CPU time (user time + sys/kernel time)"),
            (
                "max_rss_mib",
                "Memory consumption",
                "mebibytes (MiB) used while compiling",
            ),
        ):
            print(f"#### {heading}: {title}\n")
            print(f"Median of {BUILDTIME_REPETITIONS} runs, in {note}.\n")
            rows = []
            for test, (_, label, _, _) in METHODS.items():
                values = [
                    statistics.median(by_type[t][test][key]) for t in BUILDTIME_FLAGS
                ]
                cells = [
                    f"{v:.2f}" if key == "cpu_s" else format_number(v) for v in values
                ]
                rows.append([label, *cells])
            print(markdown_table(["Method", "Debug", "Release"], rows))
            print()


def render_metadata(results):
    print("### About these results\n")
    for stage, by_compiler in results["metadata"].items():
        for compiler, metadata in by_compiler.items():
            dirty = " (with uncommitted changes)" if metadata["dirty"] else ""
            pinned = metadata["pinned_cpu"]
            pinned = f"pinned to CPU {pinned}" if pinned is not None else "not pinned"
            print(
                f"* {STAGE_TITLES[stage]}, {compiler_title(results, stage, compiler)}: "
                f"{metadata['date']}, commit {metadata['commit']}{dirty}, "
                f"{metadata['cpu_model']}, {metadata['os']}, "
                f"kernel {metadata['kernel']}, {pinned}"
            )
    print()


# Rendering: charts


def plain_label(label):
    return label.replace("`", "")


def draw_chart(
    path,
    title,
    labels,
    colors,
    panels,
    size,
    xlabel,
    footer,
    legend,
    log_scale,
    value_format,
):
    """Draw a grid of horizontal bar charts that share their axes.

    panels is a list of rows, each a list of (axis title, values) for one chart,
    with one value per label. A value of None leaves out the bar.
    """
    figure, axes = plt.subplots(
        len(panels),
        len(panels[0]),
        figsize=size,
        sharex=True,
        sharey=True,
        squeeze=False,
        layout="constrained",
    )
    present = [
        v for row in panels for _, values in row for v in values if v is not None
    ]
    low, high = min(present), max(present)
    positions = list(range(len(labels)))
    for axes_row, panel_row in zip(axes, panels):
        for column, (axis, (axis_title, values)) in enumerate(zip(axes_row, panel_row)):
            axis.set_yticks(positions)
            axis.set_yticklabels([plain_label(label) for label in labels])
            if not axis.yaxis_inverted():
                axis.invert_yaxis()
            axis.tick_params(axis="y", length=0)
            axis.tick_params(axis="x", length=0)
            if log_scale:
                axis.set_xscale("log")
                axis.xaxis.set_minor_locator(NullLocator())
                axis.xaxis.set_major_formatter(
                    FuncFormatter(lambda tick, _: f"{tick:g}")
                )
                axis.set_xlim(10 ** math.floor(math.log10(low)), high * 2.4)
            else:
                axis.set_xlim(0, high * 1.2)
            for position, value, color in zip(positions, values, colors):
                if value is None:
                    continue
                axis.barh(position, value, height=0.62, color=color)
                # Put the value label just past the end of the bar:
                # with a gap proportional to the value on the log axis,
                # and a fixed one on the linear axis.
                if log_scale:
                    label_position = value * 1.12
                else:
                    label_position = value + high * 0.012
                axis.text(
                    label_position,
                    position,
                    value_format(value),
                    va="center",
                    ha="left",
                    fontsize=8,
                    color=INK_SECONDARY,
                )
            axis.set_title(axis_title, loc="left", fontsize=10, color=INK_PRIMARY)
            if column > 0:
                axis.tick_params(axis="y", labelleft=False)
    for axis in axes[-1]:
        axis.set_xlabel(xlabel)
    figure.suptitle(title, x=0.01, ha="left", fontsize=13, color=INK_PRIMARY)
    figure.legend(
        [Patch(color=color) for color in legend.values()],
        list(legend),
        loc="outside right upper",
        ncol=1,
        frameon=False,
        fontsize=9,
    )
    figure.supxlabel(footer, x=0.01, ha="left", fontsize=7, color=INK_MUTED)
    path.parent.mkdir(parents=True, exist_ok=True)
    figure.savefig(path)
    plt.close(figure)
    log(f"Wrote {path}")


def footer_text(results, stage, flags):
    # The compilers of a stage may have been run at different times, so there
    # can be a footer entry for each. Entries that are the same are shown once.
    runs = dict.fromkeys(
        f"{m['cpu_model']}, {m['kernel']}, {MARCH} {flags}; "
        f"commit {m['commit']}{'+dirty' if m['dirty'] else ''}, {m['date'][:10]}"
        for m in results["metadata"][stage].values()
    )
    return " | ".join(runs)


def render_runtime_charts(results, output_dir):
    for section in RUNTIME_SECTIONS:
        if "chart" not in section:
            continue
        rows, kinds = section["rows"], section["kinds"]
        sources = {
            compiler: benchmarks
            for compiler, benchmarks in results["runtime"].items()
            if has_values(benchmarks, section)
        }
        if not sources:
            continue
        panels = [
            [
                (
                    f"{compiler_title(results, 'runtime', compiler)}: {plain_label(kind_title)}",
                    [medians(benchmarks, row, (kind,))[0] for row in rows],
                )
                for kind, kind_title in zip(kinds, section["kind_titles"])
            ]
            for compiler, benchmarks in sources.items()
        ]
        scale = "log scale" if section["log"] else "linear scale"
        libraries = dict.fromkeys(row[1] for row in rows)
        draw_chart(
            output_dir / section["chart"],
            plain_label(section["title"]),
            [row[0] for row in rows],
            [LIBRARY_COLORS[row[1]] for row in rows],
            panels,
            (5.4 * len(kinds) + 3.9, 0.3 * len(rows) * len(sources) + 2.6),
            f"Nanoseconds of CPU time, median ({scale}); lower is better",
            footer_text(results, "runtime", "-O3 -DNDEBUG + LTO"),
            {LIBRARY_NAMES[library]: LIBRARY_COLORS[library] for library in libraries},
            section["log"],
            format_number,
        )


def render_binarysize_charts(results, output_dir):
    labels = [label for label, _, _, _ in METHODS.values()]
    colors = [LIBRARY_COLORS[test] for test in METHODS]
    compilers = results["binarysize"]
    for build_type, (cmake_type, _, flags) in BUILD_TYPES.items():
        panels = [[]]
        for compiler, by_type in compilers.items():
            data = by_type[build_type]
            library = format_mib(data["library_bytes"])
            panels[0].append(
                (
                    f"{compiler_title(results, 'binarysize', compiler)} (libscn.so {library})",
                    [data["tests"][test] / 1024 for test in METHODS],
                )
            )
        draw_chart(
            output_dir / f"benchmark/binarysize/graph-{build_type}.png",
            f"Executable size, code + data: {cmake_type} build",
            labels,
            colors,
            panels,
            (4.8 * len(compilers) + 3.9, 3.4),
            "Code + data (text + data sections) in KiB; lower is better",
            footer_text(results, "binarysize", flags),
            dict(zip(map(plain_label, labels), colors)),
            False,
            format_kib,
        )


def render(args):
    results = json.loads((REPO / args.json).read_text())
    output_dir = Path(args.output_dir) if args.output_dir else REPO
    render_metadata(results)
    if results.get("runtime"):
        render_runtime_tables(results)
        render_runtime_charts(results, output_dir)
    if results.get("binarysize"):
        render_binarysize_tables(results)
        render_binarysize_charts(results, output_dir)
    if results.get("buildtime"):
        render_buildtime_tables(results)


def run_all(args):
    if args.cpu is not None and shutil.which("taskset") is None:
        fail("--cpu needs taskset")
    governor = Path(
        f"/sys/devices/system/cpu/cpu{args.cpu or 0}/cpufreq/scaling_governor"
    )
    governor = governor.read_text().strip() if governor.exists() else "unknown"
    if governor != "performance":
        log(f"warning: the CPU frequency governor is {governor}, not performance")
    build(args)
    run(args)
    render(args)


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    subparsers = parser.add_subparsers(dest="command", required=True)
    all_parser = subparsers.add_parser("all", help="build, run, and render")
    render_parser = subparsers.add_parser(
        "render", help="print the tables and write the charts of saved results"
    )
    for subparser in (all_parser, render_parser):
        subparser.add_argument(
            "--json",
            default="build/benchmark-results.json",
            help="the results file, relative to the repository root (default: %(default)s)",
        )
        subparser.add_argument(
            "--output-dir",
            help="write the charts under this directory, with the same relative "
            "paths as in the repository (default: overwrite the charts in the repository)",
        )
    all_parser.add_argument(
        "--compilers",
        nargs="+",
        choices=COMPILERS,
        default=list(COMPILERS),
        help="default: all",
    )
    all_parser.add_argument(
        "--what",
        nargs="+",
        choices=STAGES,
        default=list(STAGES),
        help="benchmarks to build and run (default: all)",
    )
    all_parser.add_argument(
        "--cpu",
        type=int,
        help="CPU to pin the run-time and build time benchmarks to with taskset "
        "(default: not pinned)",
    )
    all_parser.add_argument(
        "--repetitions",
        type=int,
        default=3,
        help="run-time benchmark repetitions (default: %(default)s)",
    )
    all_parser.add_argument(
        "--min-time",
        type=float,
        default=0.5,
        help="minimum seconds per run-time benchmark repetition (default: %(default)s)",
    )
    all_parser.add_argument(
        "--filter",
        help="regex, passed to --benchmark_filter, to run only some run-time benchmarks",
    )
    args = parser.parse_args()
    if args.command == "all":
        run_all(args)
    else:
        render(args)


if __name__ == "__main__":
    main()
