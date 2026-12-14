"""Re-run each src/ compile from builddir/compile_commands.json with the raised warning
set, deps/ includes as system headers, under clang and gcc; write the diagnostics to
build/warn-<compiler>.txt and print counts by flag."""

import collections
import json
import pathlib
import re
import shlex
import subprocess

FLAGS: list[str] = [
    "-Wall", "-Wextra", "-Wpedantic", "-Wshadow", "-Wvla", "-Wwrite-strings",
    "-Wformat=2", "-Wsign-conversion", "-Wstrict-prototypes", "-Wold-style-definition",
    "-Wimplicit-fallthrough", "-fdiagnostics-color=never",
]
commands: list[dict[str, str]] = json.loads(pathlib.Path("/craft/builddir/compile_commands.json").read_text())
for compiler in ("clang", "gcc"):
    counts: collections.Counter[str] = collections.Counter()
    lines: list[str] = []
    for entry in commands:
        source: str = entry["file"]
        if "/src/" not in source and not source.startswith("../src/"):
            continue
        argv: list[str] = shlex.split(entry["command"])
        cxx: bool = source.endswith(".cpp")
        argv[0] = ("clang++" if cxx else "clang") if compiler == "clang" else ("g++" if cxx else "gcc")
        argv = [re.sub(r"^-I(.*deps.*)$", r"-isystem\1", a) for a in argv]
        argv = [a for a in argv if a not in ("-o",) and not a.endswith(".o") and a != "-c" and not a.startswith("-MD") and not a.startswith("-MQ") and not a.startswith("-MF") and not a.endswith(".d")]
        flags: list[str] = [f for f in FLAGS if not (cxx and f in ("-Wstrict-prototypes", "-Wold-style-definition"))]
        result = subprocess.run(argv + flags + ["-fsyntax-only"] + (["-Wshorten-64-to-32", "-Wimplicit-int-conversion"] if compiler == "clang" else []), cwd=entry["directory"], capture_output=True, text=True)
        for line in result.stderr.splitlines():
            match = re.search(r"(warning|error): .*\[(-W[^\]]+)\]", line)
            if match:
                counts[match.group(2).split(",")[0]] += 1
                lines.append(line)
            elif ": error:" in line:
                counts["error"] += 1
                lines.append(line)
    pathlib.Path(f"/craft/build/warn-{compiler}.txt").write_text("\n".join(lines) + "\n")
    print(compiler, sum(counts.values()), dict(counts.most_common()))
