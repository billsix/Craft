"""Apply the naming and scope rules to Craft's src/ C, by the survey's leads.

Rule 4: each helper with one caller that no header declares becomes `static` (it
already sits above its caller). Rule 1: the chunk coordinates computed only to be
passed on once are inlined, `find_chunk(chunked(x), chunked(z))`. Idempotent: a
definition already `static` and an already-inlined call are left as they are.
"""

import pathlib
import re

src: pathlib.Path = pathlib.Path(__file__).resolve().parents[3] / "src"

ONE_CALLER: dict[str, list[str]] = {
    "db.c": [
        "_db_commit",
        "_db_insert_block",
        "_db_insert_light",
        "_db_set_key",
    ],
    "sign.c": ["_sign_list_add"],
    "main.c": [
        "_hit_test",
        "check_workers",
        "create_chunk",
        "delete_all_chunks",
        "delete_chunks",
        "ensure_chunks",
        "ensure_chunks_worker",
        "gen_sky_buffer",
        "handle_movement",
        "handle_orientation_input",
        "has_lights",
        "initialize_craft",
        "parse_buffer",
        "player_crosshair",
        "render_sign",
        "render_wireframe",
        "reset_model",
        "set_sign",
        "toggle_light",
        "unset_sign",
        "unset_sign_face",
    ],
}

# (file, old, new): a chunk coordinate pair used once, inlined into its one use.
INLINE: list[tuple[str, str, str]] = [
    (
        "main.c",
        "      const int p = chunked(positionAndOrientation->x);\n"
        "      const int q = chunked(positionAndOrientation->z);\n"
        "      if (chunk_distance(chunk, p, q) < g->delete_radius) {",
        "      if (chunk_distance(chunk,\n"
        "                         chunked(positionAndOrientation->x),\n"
        "                         chunked(positionAndOrientation->z)) <\n"
        "          g->delete_radius) {",
    ),
    (
        "main.c",
        "void unset_sign(int x, int y, int z) {\n"
        "  const int p = chunked(x);\n"
        "  const int q = chunked(z);\n"
        "  Chunk* const chunk = find_chunk(p, q);",
        "void unset_sign(int x, int y, int z) {\n"
        "  Chunk* const chunk = find_chunk(chunked(x), chunked(z));",
    ),
    (
        "main.c",
        "void unset_sign_face(int x, int y, int z, int face) {\n"
        "  const int p = chunked(x);\n"
        "  const int q = chunked(z);\n"
        "  Chunk* const chunk = find_chunk(p, q);",
        "void unset_sign_face(int x, int y, int z, int face) {\n"
        "  Chunk* const chunk = find_chunk(chunked(x), chunked(z));",
    ),
    (
        "main.c",
        "void set_sign(int x, int y, int z, int face, const char* text) {\n"
        "  const int p = chunked(x);\n"
        "  const int q = chunked(z);\n"
        "  _set_sign(p, q, x, y, z, face, text, 1);",
        "void set_sign(int x, int y, int z, int face, const char* text) {\n"
        "  _set_sign(chunked(x), chunked(z), x, y, z, face, text, 1);",
    ),
    (
        "main.c",
        "int get_block(int x, int y, int z) {\n"
        "  const int p = chunked(x);\n"
        "  const int q = chunked(z);\n"
        "  const Chunk* const chunk = find_chunk(p, q);",
        "int get_block(int x, int y, int z) {\n"
        "  const Chunk* const chunk = find_chunk(chunked(x), chunked(z));",
    ),
]

for name, functions in ONE_CALLER.items():
    path: pathlib.Path = src / name
    text: str = path.read_text()
    for function in functions:
        definition: re.Pattern[str] = re.compile(
            rf"^(?!static )([A-Za-z_][\w \*]*\b{re.escape(function)}\([^;]*?\)\s*\{{)",
            re.MULTILINE,
        )
        text, count = definition.subn(r"static \1", text, count=1)
        already: bool = bool(
            re.search(rf"^static [\w \*]*\b{re.escape(function)}\(", text, re.MULTILINE)
        )
        assert count == 1 or already, (name, function)
    path.write_text(text)

for name, old, new in INLINE:
    path = src / name
    text = path.read_text()
    if old in text:
        assert text.count(old) == 1, old[:40]
        path.write_text(text.replace(old, new))
print("applied")
