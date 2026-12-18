"""Run repository-owned C++ quality checks using the configured target compiler."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def run_tidy(build: Path):
    entries = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    inputs = [
        entry
        for entry in entries
        if Path(entry["file"]).is_relative_to(ROOT / "src")
        and Path(entry["file"]).suffix == ".cpp"
    ]

    if not inputs:
        raise ValueError("A Pico compilation database with project sources is required")

    compiler = re.search(r'^"([^"]+)"|^(\S+)', inputs[0]["command"])
    driver = compiler.group(1) or compiler.group(2)
    target = subprocess.check_output([driver, "-dumpmachine"], text=True).strip()

    if target != "arm-none-eabi":
        raise ValueError("Expected the Arm Pico compiler")

    flags = [
        "-mcpu=cortex-m33",
        "-mthumb",
        "-march=armv8-m.main+fp+dsp",
        "-mfloat-abi=softfp",
    ]
    probe = subprocess.run(
        [driver, *flags, "-v", "-E", "-x", "c++", "-"],
        input="",
        text=True,
        capture_output=True,
        check=True,
    )
    paths = probe.stderr.split("#include <...> search starts here:", 1)[1].split(
        "End of search list.", 1
    )[0]
    arguments = [
        "--extra-arg-before=--target=" + target,
        "--header-filter=" + re.escape(ROOT.name) + r"[/\\]src[/\\]",
    ]

    for path in paths.splitlines():
        if path.strip():
            arguments += ["--extra-arg=-isystem", "--extra-arg=" + path.strip()]

    failed = False

    # Include Cleaner diagnoses direct dependencies of the main file. Headers
    # therefore need their own pass, even when every translation unit builds.
    files = [entry["file"] for entry in inputs]
    files.extend(sorted((ROOT / "src").rglob("*.hpp")))
    files.extend(sorted((ROOT / "src").rglob("*.h")))

    for source in files:
        result = subprocess.run(
            [
                "clang-tidy",
                "-p",
                str(build),
                "--warnings-as-errors=*",
                *arguments,
                source,
            ],
            cwd=ROOT,
        )
        failed |= result.returncode != 0

    if failed:
        sys.exit(1)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["format", "format-check", "tidy"])
    parser.add_argument("build", nargs="?", type=Path)

    args = parser.parse_args()

    if args.action == "tidy":
        run_tidy(args.build.resolve())
    else:
        files = sorted(
            p
            for folder in ["src", "tests"]
            for p in (ROOT / folder).rglob("*")
            if p.suffix in {".cpp", ".hpp", ".h"}
        )
        flags = ["--dry-run", "--Werror"] if args.action == "format-check" else ["-i"]
        subprocess.run(["clang-format", *flags, *files], check=True)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
