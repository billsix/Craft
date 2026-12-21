# Container template conformance

**Completed:** 2026-12-21, on branch `template-conformance-2026-12-21` (fleet check,
William Emerison Six <billsix@gmail.com>: "go ahead with the fleet conformance check").

**Source:** github.com/billsix/runClaudeInContainer
`tasks/review/2026/12/21/fleet-template-conformance.md`, findings 3 and 8.

## What was done

- `entrypoint/01-install-base.sh` no longer passes `--skip-unavailable`.
- The Makefile names the mount path once, `REPO_MOUNT = /craft`, used by the mount and
  by `shell-exec`.
- `CLAUDE.md`: Fedora 45 (it said 44), and the billsEmacsConfigs reference as its GitHub
  URL instead of a sandbox path.

## Verification

`make image` built on Fedora 45 with the flag gone (it compiles the Meson client
in-image). `make -n shell-exec CMD=true` still mounts the repository at `/craft/` and
`cd`s there.
