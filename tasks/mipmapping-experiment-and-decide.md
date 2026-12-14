# Mipmapping: look at it in the game and choose the default

**Status:** blocked

**Priority:** 5

**Difficulty:** 1

**Started:** 2026-08-27 (William Emerison Six <billsix@gmail.com>)

**Blocked on:** the maintainer looking at the mipmapped blocks in the running game.

**Recheck:** the answer to Open question 1 is recorded in this doc.

## BLUF

Mipmapping is implemented in the OpenGL backend and switchable at run time. Decide by
eye whether it stays on by default, goes off by default, or is removed. Done means the
default in `src/main.c` (`bool do_mipmapping`) matches the decision.

## Context

- The implementation and its limits: `tasks/reference/mipmapping-feasibility.md` and the
  done-record `tasks/archive/2026/12/14/implement-mipmapping-texture-array.md`.
- The plan for this task was a headless experiment ladder (nearest-mip, trilinear, then
  the texture array). That was overtaken on 2026-12-14, when the maintainer asked for
  the texture-array version directly. A headless comparison from that night is
  `build/shots/compare-far.png` (gitignored; off on top, on below).
- To compare in the game: `make run` (or `make shell`, then `craft`), press Escape, open
  the "Rendering Suppression" tab, toggle "Mipmapping". Up close nothing changes
  (magnification stays nearest); the difference is in distant blocks and grazing ground.

## Open questions

1. With mipmapping on, distant blocks are smoother and shimmer less, at the cost of some
   crispness and slightly thinner distant foliage. Keep it on by default (recommended:
   the near view is unchanged), default it off, or remove it?
