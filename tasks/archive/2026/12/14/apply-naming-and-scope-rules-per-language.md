# Apply the naming and scope rules, per language (done 2026-12-14)

The five naming and scope rules of the shared coding standards
(github.com/billsix/runClaudeInContainer `tasks/reference/`, each language's "Locals and
helpers" section) applied to the code in github.com/billsix/Craft that the maintainer
owns. Done in the overnight batch authorized by William Emerison Six
<billsix@gmail.com>, 2026-12-14. Fleet source: github.com/billsix/towersofhanoi
`tasks/apply-naming-and-scope-rules-per-language-across-repositories.md`.

## Scope

- **Swept:** `src/` (C and C++), `tests/smoke.c`, `tools/*.sh`.
- **Left out:** `deps/` (vendored third-party code); `entrypoint/*.sh` (done fleet-wide
  2026-11-26); the root Python server (`server.py`, `world.py`, `builder.py`), which
  `tasks/revive-python-server.md` will rewrite and which cannot run today; the Vulkan
  backend (`vulkan_render.c`, `gui-vulkan.cpp`), which does not build and belongs to the
  Vulkan task.

The survey (`survey_names_and_scope.py`, per language, excluding the trees above)
returned 49 one-caller functions and about 110 locals used once.

## C

- **Rule 4:** the 26 one-caller helpers no header declares became `static`
  (`_db_insert_block`, `_hit_test`, `create_chunk`, `render_sign`, …). Each already sat
  above its caller; they were not moved next to it. Most callers are `main()` or the
  main loop, so moving them would reorder most of the 3,000-line `main.c` and bury the
  change. Left external: functions passed by name as callbacks (the GLFW `on_*`
  handlers, `recv_worker`, `worker_run`, `db_worker_run`, `map_set_func`,
  `write_function`, `GLMessageCallback`) and the smoke harness's `exercise_*` phases.
- **Rule 1:** chunk coordinates computed only to be passed on once were inlined
  (`find_chunk(chunked(x), chunked(z))` in `set_sign`, `unset_sign`, `unset_sign_face`,
  `get_block`, and the delete-radius test).
- **Left alone, by the rule's own exceptions:** sqlite column reads (`x`, `y`, `z`, `w`
  name each column of a row); the terrain noise layers in `world.c`; the matrix index
  arithmetic in `matrix.c`; locals whose value is a `strlen`; `p`/`q` pairs reused
  across a loop; out-parameter writes (`*vx = …`); values feeding the chunk score's bit
  fields; locals read before their source changes (`--count`, `--list->size`).
- **Rule 5** (no shadowing) is enforced by `-Wshadow` in the gate since the
  modernization sweep of the same night.

## C++

`gui.cpp`: `tab_bar_flags` inlined into `BeginTabBar`. The other leads are ImGui state
that must persist (a function-local `static`, global render toggles) and stay.

## bash

One lead, `tools/update_dep_common.sh`'s `local name="$1" src="$2"`: naming positional
parameters is the case the rule keeps. No change.

## Verification

In the `craft` image: clang and gcc builds green under the `-Werror` gate; ASan and
UBSan smoke harness green; a headless frame matched the earlier frames.
