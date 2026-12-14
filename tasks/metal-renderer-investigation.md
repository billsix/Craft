# Investigate a Metal renderer

**Status:** proposed — needs go-ahead

**Priority:** 8

**Difficulty:** 6

**Created:** 2026-12-14 (William Emerison Six <billsix@gmail.com>), split from the
archived `tasks/archive/2026/12/14/graphics-backends-vulkan-metal-d3d.md`; absorbs the
Metal roadmap that was in `TODO.md`.

## BLUF

Find out what a Metal backend for Craft would take on macOS, and write it up. Done means
a short design in `tasks/reference/` (or an addition to
`tasks/reference/adding-a-graphics-backend.md`) and an implementation task, or a
recorded decision not to build one.

## Context

- The seam and the draw paths: `tasks/reference/adding-a-graphics-backend.md`.
- The roadmap `TODO.md` held, in order: build option; open a black window from a
  modified window set-up; `metal_render.{c,h}` with every function stubbed; run the
  blank app; draw the sky; draw the blocks; the rest, following `main.c`'s event loop.
- macOS only, so not testable in the Linux container; it needs the maintainer's Mac.
- Questions to answer: Objective-C file or the C++ `metal-cpp` headers; MSL written by
  hand or cross-compiled from the GLSL (SPIRV-Cross, sharing the Vulkan backend's
  SPIR-V); whether MoltenVK over the Vulkan backend makes a native Metal backend
  unnecessary.
