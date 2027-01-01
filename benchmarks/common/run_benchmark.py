"""Run one Release comparison, optionally timing two single-file builds."""
import argparse
import csv
import os
import platform
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

from plot_results import TARGETS, plot


BENCHMARKS = Path(__file__).resolve().parents[1]
FIELDS = ("module", "system", "compiler", "case", "input_bytes", "iterations",
          "implementation", "workspace_bytes", "sample", "elapsed_ns", "token")


def check_compiler(args):
    # A repeated -DCMAKE_CXX_COMPILER=clang-cl can leave the bare command
    # in the cache. The active CMake compiler file keeps the resolved path.
    cache = (args.build_dir / "CMakeCache.txt").read_text(encoding="utf-8")
    version = []
    for part in ("MAJOR", "MINOR", "PATCH"):
        values = re.findall(rf"^CMAKE_CACHE_{part}_VERSION:INTERNAL=(\d+)$", cache, re.M)
        if len(values) != 1:
            raise SystemExit("Cannot identify the CMake version in the build directory.")
        version.append(values[0])
    info = args.build_dir / "CMakeFiles" / ".".join(version) / "CMakeCXXCompiler.cmake"
    if not info.is_file():
        raise SystemExit("Cannot find the configured C++ compiler in the build directory.")
    paths = re.findall(r'^set\(CMAKE_CXX_COMPILER "([^"]+)"\)$',
                       info.read_text(encoding="utf-8"), re.M)
    compiler = shutil.which(args.compiler)
    if len(paths) != 1 or not compiler or Path(compiler).absolute() != Path(paths[0]):
        raise SystemExit("--compiler must match CMAKE_CXX_COMPILER in the build directory.")
    args.compiler = paths[0]


def compile_samples(args, labels, directory, toolchain):
    source = BENCHMARKS / args.module / "compile_time.cpp"
    if not source.is_file():
        raise SystemExit("Compile probes require a checkout of the sources.")
    compiler = Path(args.compiler).name.lower()
    cl = compiler in ("cl", "cl.exe")
    msvc = cl or compiler in ("clang-cl", "clang-cl.exe")
    if msvc:
        flags = ["/nologo", "/c", "/EHsc", "/MD", "/utf-8", "/std:c++14",
                 "/Zc:__cplusplus", "/O2", "/DNDEBUG", "/Foprobe.obj"]
    else:
        flags = ["-c", "-std=c++11", "-O3", "-DNDEBUG", "-o", "probe.o"]
    for root in (BENCHMARKS.parent, BENCHMARKS):
        flags.append(("/I" if msvc else "-I") + str(root))
    if args.boost_include:
        include = str(args.boost_include.resolve())
        if msvc:
            # cl ignores /external:I without an explicit /external:W level.
            flags.append(("/I" if cl else "/external:I") + include)
        else:
            flags += ["-isystem", include]

    for sample in range(7):
        for label in (labels if sample % 2 else labels[::-1]):
            command = [args.compiler, *flags]
            if label == "Lumex":
                command.append(("/D" if msvc else "-D") + "LUMEX_BENCH_LIBRARY")
            command.append(str(source))
            start = time.perf_counter_ns()
            subprocess.run(command, cwd=directory, check=True)
            elapsed = time.perf_counter_ns() - start
            if sample:
                yield [toolchain, "compile_time", "", 1, label, "", sample, elapsed, ""]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module", choices=TARGETS)
    parser.add_argument("--build-dir", required=True, type=Path)
    parser.add_argument("--config", choices=["Release"], default="Release")
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--compiler", help="also compile the two probes with this compiler")
    parser.add_argument("--boost-include", type=Path, help="Boost include root for the probes")
    args = parser.parse_args()
    if args.compiler:
        check_compiler(args)
    name = "Lumex" + TARGETS[args.module] + "Bench" + (".exe" if os.name == "nt" else "")
    folder = args.build_dir / "bin"
    exe = folder / name
    if not exe.is_file():
        exe = folder / "Release" / name
    if not exe.is_file():
        parser.error(f"Build {name} in Release mode first.")
    command = [str(exe.resolve())]
    if args.module == "interprocess":
        # Give each process its own directory for the lock file and payload.
        args.out_dir.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=args.out_dir.resolve()) as directory:
            output = subprocess.check_output(command, cwd=directory, text=True)
    else:
        output = subprocess.check_output(command, text=True)
    rows = list(csv.reader(output.splitlines()))
    if not rows or any(len(row) != 9 or not row[0].endswith(" Release") for row in rows):
        parser.error("Expected paired samples from a Release build.")
    labels = list(dict.fromkeys(row[4] for row in rows))
    if len(labels) != 2 or labels[0] != "Lumex" or not labels[1]:
        parser.error("Expected Lumex and one reference implementation.")
    args.out_dir.mkdir(parents=True, exist_ok=True)
    if args.compiler:
        with tempfile.TemporaryDirectory(dir=args.out_dir.resolve()) as directory:
            rows.extend(compile_samples(args, labels, directory, rows[0][0]))
    path = args.out_dir / "samples.csv"
    system = f"{platform.system()} {platform.version()} {platform.machine()}"
    with path.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(FIELDS)
        for row in rows:
            writer.writerow([args.module, system, *row])
    plot(path)


if __name__ == "__main__":
    main()
