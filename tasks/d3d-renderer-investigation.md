# Investigate a Direct3D renderer

**Status:** proposed — needs go-ahead

**Priority:** 9

**Difficulty:** 6

**Created:** 2026-12-14 (William Emerison Six <billsix@gmail.com>), split from the
archived `tasks/archive/2026/12/14/graphics-backends-vulkan-metal-d3d.md`.

## BLUF

Find out what a Direct3D backend for Craft would take on Windows, and write it up. Done
means a short design and an implementation task, or a recorded decision not to build
one.

## Context

- The seam and the draw paths: `tasks/reference/adding-a-graphics-backend.md`.
- No code and no earlier roadmap exist.
- Windows only, so not testable in the Linux container.
- Questions to answer: D3D11 (simpler, enough for Craft's draw calls) or D3D12; HLSL by
  hand or cross-compiled from SPIR-V; whether the Vulkan backend on Windows already
  covers the need.
