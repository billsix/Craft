# Graphics backends: Vulkan / Metal / D3D (split 2026-12-14)

An umbrella for three maintainer bullets: *"Add vulkan implementation, or at least
investigate how it would be done"*, and the same for Metal and Direct3D. The 2026-08-27
investigation found the Vulkan game renderer to be empty stubs (only `gui-vulkan.cpp`
holds real Vulkan code), no Metal or Direct3D code, and roadmaps for Vulkan and Metal in
`TODO.md`.

Decision (William Emerison Six <billsix@gmail.com>, 2026-12-14, answering the open
question "sure"): one shared reference doc plus a task per backend, with the `TODO.md`
roadmaps moved into them. Done that way:

- `tasks/reference/adding-a-graphics-backend.md`: the seam (it is `#ifdef`s in `main.c`,
  not a function table), the draw paths, build wiring, platform constraints.
- `tasks/vulkan-renderer.md`: the implementation, in milestones; absorbs the Vulkan
  roadmap.
- `tasks/metal-renderer-investigation.md`: absorbs the Metal roadmap.
- `tasks/d3d-renderer-investigation.md`.

`TODO.md` held only those two roadmaps and was deleted; `CLAUDE.md`, `README.md` and
`tasks/reference/architecture-overview.md` point at the new tasks.
