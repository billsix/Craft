"""Rewrite an empty C parameter list `name()` to `name(void)` at each listed site.

The sites (data/proto-sites.txt, `file:line` from the repository root) are where clang
or gcc reported -Wstrict-prototypes or -Wold-style-definition. On each listed line the
first parameter list is the declared function's own; it is rewritten only when empty,
so a call later on the line (`rand()`) is never touched. Idempotent: a second run finds
every first list already `(void)`.
"""

import pathlib
import re

root: pathlib.Path = pathlib.Path(__file__).resolve().parents[3]
sites: list[str] = (
    (pathlib.Path(__file__).parent / "data/proto-sites.txt").read_text().split()
)
FIRST_LIST: re.Pattern[str] = re.compile(r"\b[A-Za-z_]\w*\(")
changed: int = 0
for site in sites:
    relative, line_text = site.rsplit(":", 1)
    path: pathlib.Path = root / relative
    lines: list[str] = path.read_text().splitlines(keepends=True)
    index: int = int(line_text) - 1
    line: str = lines[index]
    first: re.Match[str] | None = FIRST_LIST.search(line)
    rewritten: str = (
        line[: first.end()] + "void" + line[first.end() :]
        if first is not None and line[first.end() : first.end() + 1] == ")"
        else line
    )
    if rewritten != line:
        lines[index] = rewritten
        path.write_text("".join(lines))
        changed += 1
print(f"rewrote {changed} of {len(sites)} sites")
