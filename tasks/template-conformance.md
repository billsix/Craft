# Container template conformance: --skip-unavailable, REPO_MOUNT, Fedora 45 in the docs

**Status:** in progress (fleet check, William Emerison Six <billsix@gmail.com>,
2026-12-21: "go ahead with the fleet conformance check")

**Priority:** 4

**Difficulty:** 1

**Source:** github.com/billsix/runClaudeInContainer
`tasks/review/2026/12/21/fleet-template-conformance.md`, findings 3 and 8.

## BLUF

`entrypoint/01-install-base.sh` passes `--skip-unavailable`, which hides a renamed
package; the Makefile spells the mount `/craft` twice instead of a `REPO_MOUNT`
variable; `CLAUDE.md` says Fedora 44 where the Dockerfile is on 45. Done means all three
are fixed and the image builds.

## Open questions

None.
