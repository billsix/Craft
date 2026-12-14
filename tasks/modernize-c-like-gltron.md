# Modernize Craft's C like the gltron sweep (done 2026-12-14)

A behavior-preserving modernization of the first-party `src/` code, on the method of
github.com/billsix/gltron-mirror `tasks/archive/2026/10/17/c-modernization-sweep.md`. It
supersedes the archived `port-to-c23` and `const-correctness-sweep` tasks; the `const`
pass shipped earlier (commit `e3c9a394`). Done in the overnight batch authorized by
William Emerison Six <billsix@gmail.com>, 2026-12-14.

## What changed

- **Warning gate.** `meson.build` builds `src/` as the static library `craft_src` with
  `-Wall -Wextra -Wpedantic -Wshadow -Wvla -Wwrite-strings -Wformat=2 -Wsign-conversion -Wimplicit-fallthrough`,
  `-Wstrict-prototypes -Wold-style-definition` for C, and
  `-Wshorten-64-to-32 -Wimplicit-int-conversion` under clang, with `werror`. `deps/` is
  compiled into `craft` ungated, and its headers are system headers for `src/`. The
  flags were confirmed in `compile_commands.json`, not trusted from exit 0.
- **C23.** The Meson build is gnu23, pinned on `craft_src` as well because reconfiguring
  an older build directory keeps its `c_std`. CMake stays at C11: MSVC carries the
  Windows build, so `src/` keeps to C11 syntax (`NULL`, `_Static_assert`, no `[[...]]`).
- **The worklist** (298 warnings under gcc, 217 under clang) cleared class by class:
  - 72 empty parameter lists became `(void)` prototypes. That exposed
    `gui_init(g->window)` passing an argument both C++ definitions ignore; the call now
    passes none.
  - GL uniform locations became `int32_t` (`GLint` at both ends); attribute locations
    stay unsigned with one cast at `glGetAttribLocation`.
  - `ring_alloc`, `sign_list_alloc` and `map_alloc` take unsigned sizes to match their
    fields; the other sign and width conversions are casts at the boundary.
  - Shadowed locals were renamed (`light` to `face_light` in the mesher, and others).
  - Callback parameters fixed by GLFW, `GLDEBUGPROC` and `thrd_start_t` signatures are
    marked `(void)name;`.
  - The `N,` and `S,` protocol lines scan with literal formats, their widths tied to the
    buffers by `_Static_assert`.
- **Checked allocation.** Every `malloc`/`calloc` in `src/*.c` goes through
  `malloc_or_exit` / `calloc_or_exit` (`util.c`), which print and `exit(1)` on
  exhaustion, Craft's existing fatal-error strategy (now stated in `CLAUDE.md`).

## Behavior changes (each a fix)

- `/identity` and `/login` scanned `%128s` into 128-byte buffers, a one-byte overflow;
  now `%127s`.
- `char_width` indexed its 128-entry table with a possibly negative `char`; a non-ASCII
  byte now has width 0.
- A database path longer than its buffer is still truncated, and now reported on stderr.
- An allocation failure exits with a message instead of dereferencing `NULL`.

## Left alone, with reasons

- Dead state removed rather than kept: the client byte counters (read only by a
  commented-out `printf`) and an unused running total in `cube.c`.
- The one `strcpy` (`util.c`) copies into an exactly sized buffer; `snprintf` gains
  nothing there.
- The Vulkan backend: its build was already broken on `master` (`gl_render.h` uses GL
  types; the ImGui Vulkan API drifted), so `vulkan_render.c` and `gui-vulkan.cpp` were
  not swept. They join the gate when the Vulkan task makes them build.
- `[[nodiscard]]` on the allocators: C23-only syntax, which the C11 CMake build forbids.

## Verification

In the `craft` image (freshly built 2026-12-14): Meson builds under clang and gcc green
with the gate; the ASan and UBSan smoke harness passed through Meson's `sanitizer_gate`
option (the image has no `cmake`, so `make sanitize` cannot run in it); and a headless
frame (Xvfb, Mesa llvmpipe) matched the pre-sweep frame except the fps counter. The
gameplay paths a single frame does not reach (networking, typing commands, the sign
protocol) are unverified at runtime.
