"""Route every allocation in src/*.c through util.c's malloc_or_exit / calloc_or_exit.

Adds the two functions to util.h and util.c, rewrites each `malloc(` / `calloc(` call in
the first-party C files to the checked form, and includes util.h where a rewritten file
lacked it. The Vulkan C++ glue is left to the Vulkan task. Idempotent: a second run
finds nothing to rewrite.
"""

import pathlib
import re

src: pathlib.Path = pathlib.Path(__file__).resolve().parents[3] / "src"

DECLARATIONS: str = """
// Allocation that does not return NULL: on exhaustion it prints the request size and
// exits, as Craft does for its other fatal errors. The caller owns the result and
// releases it with free().
void* malloc_or_exit(size_t size);
void* calloc_or_exit(size_t count, size_t size);
"""
DEFINITIONS: str = """
void* malloc_or_exit(size_t size) {
  void* const result = malloc(size);
  if (result == NULL && size != 0) {
    fprintf(stderr, "out of memory allocating %zu bytes\\n", size);
    exit(1);
  }
  return result;
}

void* calloc_or_exit(size_t count, size_t size) {
  void* const result = calloc(count, size);
  if (result == NULL && count != 0 && size != 0) {
    fprintf(stderr, "out of memory allocating %zu x %zu bytes\\n", count, size);
    exit(1);
  }
  return result;
}
"""
CALL: re.Pattern[str] = re.compile(r"(?<![\w.>])(malloc|calloc)\(")

header: pathlib.Path = src / "util.h"
header_text: str = header.read_text()
if "malloc_or_exit" not in header_text:
    header_text = header_text.replace(
        "#define _util_h_\n", "#define _util_h_\n\n#include <stddef.h>\n", 1
    )
    header_text = header_text.replace(
        "double rand_double(void);\n", "double rand_double(void);\n" + DECLARATIONS, 1
    )
    header.write_text(header_text)

rewritten: int = 0
for path in sorted(src.glob("*.c")):
    text: str = path.read_text()
    if path.name == "util.c" and "malloc_or_exit(size_t size) {" in text:
        body_start: int = text.index("\nvoid* malloc_or_exit(size_t size) {")
        head, tail = text[:body_start], text[body_start:]
        new_head, count = CALL.subn(r"\1_or_exit(", head)
        tail_end: int = tail.index("\n}\n", tail.index("calloc_or_exit(size_t count")) + 3
        new_tail, tail_count = CALL.subn(r"\1_or_exit(", tail[tail_end:])
        text, count = new_head + tail[:tail_end] + new_tail, count + tail_count
    else:
        text, count = CALL.subn(r"\1_or_exit(", text)
    if path.name == "util.c" and "malloc_or_exit(size_t size) {" not in text:
        text = text.replace(
            "double rand_double(void) {", DEFINITIONS.lstrip("\n") + "\ndouble rand_double(void) {", 1
        )
    if count and '#include "util.h"' not in text:
        last_local: int = text.rindex('#include "')
        line_end: int = text.index("\n", last_local) + 1
        text = text[:line_end] + '#include "util.h"\n' + text[line_end:]
    if count:
        path.write_text(text)
        rewritten += count
        print(f"{path.name}: {count} call(s)")
    elif path.name == "util.c":
        path.write_text(text)
print(f"rewrote {rewritten} calls")
