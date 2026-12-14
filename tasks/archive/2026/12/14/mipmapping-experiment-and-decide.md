# Mipmapping is off by default, with a checkbox to turn it on (done 2026-12-14)

The OpenGL backend mipmaps the block atlas as a texture array
(`tasks/archive/2026/12/14/implement-mipmapping-texture-array.md`). The maintainer
looked at it and decided (William Emerison Six <billsix@gmail.com>, 2026-12-14):
mipmapping is **off by default** and stays optional through a checkbox in the ImGui
window.

- `src/main.c`: `bool do_mipmapping = false;`.
- `src/gui.cpp`: the "Mipmapping" checkbox moved out of the "Rendering Suppression" tab
  (it suppresses nothing) into its own "Texture Filtering" tab, with a line saying what
  it does. Escape opens the window.
- `tasks/reference/mipmapping-feasibility.md` and
  `tasks/reference/architecture-overview.md` state the new default and tab.

Checks: the clang and gcc builds pass the `-Werror` gate. A headless frame at the
default matches the earlier mipmapping-off frame except for 23 pixels (the fps counter),
and differs from the mipmapping-on frame by about 8,800 pixels at distance. In that run
the ImGui sample windows ("Hello, world!" and the Dear ImGui demo, both open by default)
covered Craft's own panel, so the tab itself was not seen in the screenshot.
