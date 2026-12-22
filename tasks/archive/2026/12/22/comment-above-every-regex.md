# A comment above every regular expression

**Completed:** 2026-12-22, on branch `regex-comments-2026-12-22` (William Emerison Six
<billsix@gmail.com>, 2026-12-22: approved the fan-out,
`tasks/archive/2026/12/22/comment-above-every-regex-fan-out.md` in
github.com/billsix/runClaudeInContainer).

## What was done

Every regular expression in this repository's own code got a plain-words comment above
it, per "A regular expression gets a comment above it" in
github.com/billsix/runClaudeInContainer `tasks/reference/code-style-conventions.md`.
`tasks/adhoc/comment-above-every-regex/discover.sh` (the fan-out's discovery script,
plus `--extended-regexp` and the C, JavaScript and Emacs Lisp idioms) listed 18 sites in
`data/regex-sites.txt`; 12 comments were added. The script and its list were removed
when this task was archived; they are in the work commit.

- `Makefile`: the `help` target's `grep --extended-regexp` (which lists each target with
  a `## description` comment) got its comment above `.PHONY: help`, outside the recipe.
- `server.py`: one comment above the list of six chat-command patterns, naming each
  command and its groups. `.githooks/pre-commit` (the staged C and C++ files),
  `tools/update-sqlite.sh` (the amalgamation link on the download page, added to the
  comment already there) and the three `tasks/adhoc/vulkan-renderer/` scripts got one
  comment per pattern.
- Not commented: `tools/update_dep_common.sh`, a shared vendored copy of the canonical
  in github.com/billsix/runClaudeInContainer `tasks/reference/` (identical to it; its
  pattern is a parameter, described above the function).
- Excluded beyond the fan-out's standing exclusions: `deps/` (third-party, never
  edited).

## Verification

`make help` still prints the target list. `python3 -m py_compile` passes on the three
adhoc scripts; `server.py` is Python 2 (`print line`) and fails it on `master` too.
`bash -n` and `sh -n` pass on `tools/update-sqlite.sh` and `.githooks/pre-commit`;
shellcheck reports only SC1091 (the sourced helper not followed), as on `master`.
`ruff format --check` reports the same one unformatted file (`gfx_seam.py`) as on
`master`; Craft's format gate (`entrypoint/format.sh`) covers only `src/` C code, which
was not changed.
