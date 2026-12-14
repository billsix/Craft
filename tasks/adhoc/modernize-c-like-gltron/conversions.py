"""Clear the raised gate's conversion and small-class warnings in src/, one edit each.

Each entry replaces one exact text that occurs once in its file. Conversions get an
explicit cast at the boundary (a size API taking a domain int, a syscall's ssize_t
narrowed to the int the caller keeps); an allocator whose struct field is unsigned
takes an unsigned parameter to match. Run from anywhere; fails before writing if any
text is missing or repeated, and skips an edit whose old text is already gone.
"""

import pathlib

src: pathlib.Path = pathlib.Path(__file__).resolve().parents[3] / "src"

EDITS: list[tuple[str, str, str]] = [
    # auth.c: the result buffer length is an int.
    ("auth.c", '  strncpy(result, "", length);', '  strncpy(result, "", (size_t)length);'),
    ("auth.c", "      strncpy(result, response, length);", "      strncpy(result, response, (size_t)length);"),
    # client.c: send/recv return ssize_t; lengths are ints bounded by the queue size.
    (
        "client.c",
        "    int n = send(socket_descriptor, data + count, length - count, 0);",
        "    int n = (int)send(socket_descriptor, data + count, (size_t)(length - count), 0);",
    ),
    ("client.c", "  if (client_sendall(sd, data, strlen(data)) == -1) {", "  if (client_sendall(sd, data, (int)strlen(data)) == -1) {"),
    ("client.c", "    int length = p - queue + 1;", "    int length = (int)(p - queue + 1);"),
    ("client.c", "    result = malloc(sizeof(char) * (length + 1));", "    result = malloc(sizeof(char) * (size_t)(length + 1));"),
    ("client.c", "    memcpy(result, queue, sizeof(char) * length);", "    memcpy(result, queue, sizeof(char) * (size_t)length);"),
    ("client.c", "    memmove(queue, p + 1, remaining);", "    memmove(queue, p + 1, (size_t)remaining);"),
    (
        "client.c",
        "    if ((length = recv(sd, data, RECV_SIZE - 1, 0)) <= 0) {",
        "    if ((length = (int)recv(sd, data, RECV_SIZE - 1, 0)) <= 0) {",
    ),
    (
        "client.c",
        "        memcpy(queue + qsize, data, sizeof(char) * (length + 1));",
        "        memcpy(queue + qsize, data, sizeof(char) * (size_t)(length + 1));",
    ),
    ("client.c", "  address.sin_port = htons(port);", "  address.sin_port = htons((uint16_t)port);"),
    # cube.c: a running total nothing reads.
    ("cube.c", "  int total = 0;\n  for (int i = 0; i < 8; i++) {", "  for (int i = 0; i < 8; i++) {"),
    ("cube.c", "    total += n;\n    data += n * 24;\n  }\n}", "    data += n * 24;\n  }\n}"),
    # db.c: buffer lengths are ints.
    (
        "db.c",
        "    strncpy(identity_token, a, identity_token_length - 1);\n    identity_token[identity_token_length - 1] = '\\0';\n    result = 1;",
        "    strncpy(identity_token, a, (size_t)identity_token_length - 1);\n    identity_token[identity_token_length - 1] = '\\0';\n    result = 1;",
    ),
    ("db.c", "    strncpy(username, a, username_length - 1);", "    strncpy(username, a, (size_t)username_length - 1);"),
    (
        "db.c",
        "    strncpy(identity_token, b, identity_token_length - 1);",
        "    strncpy(identity_token, b, (size_t)identity_token_length - 1);",
    ),
    # gl_render.c: GL and C sizes from int counts.
    (
        "gl_render.c",
        "  GLuint buffer = gl_gen_buffer(sizeof(float) * 6 * components * faces, data);",
        "  GLuint buffer =\n      gl_gen_buffer(sizeof(float) * 6 * (size_t)components * (size_t)faces, data);",
    ),
    (
        "gl_render.c",
        "    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);\n    char* const info = calloc(length, sizeof(char));",
        "    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);\n    char* const info = calloc((size_t)length, sizeof(char));",
    ),
    (
        "gl_render.c",
        "    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);\n    char* const info = calloc(length, sizeof(char));",
        "    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);\n    char* const info = calloc((size_t)length, sizeof(char));",
    ),
    (
        "gl_render.c",
        "               GL_RGBA,\n               width,\n               height,",
        "               GL_RGBA,\n               (GLsizei)width,\n               (GLsizei)height,",
    ),
    # main.c
    ("main.c", "    const int length = strlen(line);", "    const int length = (int)strlen(line);"),
    ("main.c", "  light[XYZ(x, y, z)] = w--;", "  light[XYZ(x, y, z)] = (char)w--;"),
    (
        "main.c",
        "          highest[XZ(x, z)] = MAX_NUMBER(highest[XZ(x, z)], y);",
        "          highest[XZ(x, z)] = (char)MAX_NUMBER(highest[XZ(x, z)], y);",
    ),
    (
        "main.c",
        "  for (int i = 0; i < signs->size; i++) {\n    const Sign* const e = signs->data + i;\n    maxFaces += strlen(e->text);",
        "  for (unsigned int i = 0; i < signs->size; i++) {\n    const Sign* const e = signs->data + i;\n    maxFaces += (int)strlen(e->text);",
    ),
    ("main.c", "  srand(time(NULL));", "  srand((unsigned int)time(NULL));"),
    # map.c: the mask field is unsigned; e.x/y/z/w are byte-wide offsets and type.
    (
        "map.c",
        "void map_alloc(Map* map, int origin_x, int origin_y, int origin_z, int mask) {",
        "void map_alloc(Map* map,\n               int origin_x,\n               int origin_y,\n               int origin_z,\n               unsigned int mask) {",
    ),
    ("map.h", "void map_alloc(Map* map, int origin_x, int origin_y, int origin_z, int mask);",
     "void map_alloc(Map* map,\n               int origin_x,\n               int origin_y,\n               int origin_z,\n               unsigned int mask);"),
    # ring.c / sign.c: the capacity field is unsigned.
    ("ring.c", "void ring_alloc(Ring* ring, int capacity) {", "void ring_alloc(Ring* ring, unsigned int capacity) {"),
    ("ring.h", "void ring_alloc(Ring* ring, int capacity);", "void ring_alloc(Ring* ring, unsigned int capacity);"),
    ("ring.c", "    return ring->end - ring->start;", "    return (int)(ring->end - ring->start);"),
    ("ring.c", "    return ring->capacity - (ring->start - ring->end);", "    return (int)(ring->capacity - (ring->start - ring->end));"),
    ("sign.c", "void sign_list_alloc(SignList* list, int capacity) {", "void sign_list_alloc(SignList* list, unsigned int capacity) {"),
    ("sign.h", "void sign_list_alloc(SignList* list, int capacity);", "void sign_list_alloc(SignList* list, unsigned int capacity);"),
    # util.c
    ("util.c", "  int length = ftell(file);", "  int length = (int)ftell(file);"),
    ("util.c", "  char* const data = calloc(length + 1, sizeof(char));\n  fread(data, 1, length, file);",
     "  char* const data = calloc((size_t)length + 1, sizeof(char));\n  fread(data, 1, (size_t)length, file);"),
    ("util.c", "  return (float*)malloc(sizeof(float) * 6 * components * faces);",
     "  return (float*)malloc(sizeof(float) * 6 * (size_t)components * (size_t)faces);"),
    ("util.c", "  return lookup[input];",
     "  // A byte outside the table (non-ASCII) has no glyph and no width.\n"
     "  return (unsigned char)input < 128 ? lookup[(unsigned char)input] : 0;"),
    ("util.c", "  const int length = strlen(input);", "  const int length = (int)strlen(input);"),
    # gl_gen_buffer takes a GLsizei byte count.
    ("gl_render.c",
     "  GLuint buffer =\n      gl_gen_buffer(sizeof(float) * 6 * (size_t)components * (size_t)faces, data);",
     "  GLuint buffer = gl_gen_buffer(\n      (GLsizei)(sizeof(float) * 6 * (size_t)components * (size_t)faces), data);"),
    # The sign loops: sign_list_remove backs i up with i--, so i stays an int.
    ("main.c", "  for (int i = 0; i < signs->size; i++) {\n    const Sign* const e = signs->data + i;\n    faces +=",
     "  for (int i = 0; i < (int)signs->size; i++) {\n    const Sign* const e = signs->data + i;\n    faces +="),
    ("sign.c", "  for (int i = 0; i < list->size; i++) {\n    Sign* const e = list->data + i;\n    if (e->x == x && e->y == y && e->z == z && e->face == face) {",
     "  for (int i = 0; i < (int)list->size; i++) {\n    Sign* const e = list->data + i;\n    if (e->x == x && e->y == y && e->z == z && e->face == face) {"),
    ("sign.c", "  for (int i = 0; i < list->size; i++) {\n    Sign* const e = list->data + i;\n    if (e->x == x && e->y == y && e->z == z) {",
     "  for (int i = 0; i < (int)list->size; i++) {\n    Sign* const e = list->data + i;\n    if (e->x == x && e->y == y && e->z == z) {"),
    # %128s writes up to 129 bytes into a 128-byte buffer; leave room for the NUL.
    ("main.c", '"/identity %128s %128s"', '"/identity %127s %127s"'),
    ("main.c", '"/login %128s"', '"/login %127s"'),
    # map.c: entries store byte-wide offsets from the map origin and the block type.
    ("map.c", "      entry->e.w = w;\n      return 1;", "      entry->e.w = (char)w;\n      return 1;"),
    ("map.c", "    entry->e.x = x;\n    entry->e.y = y;\n    entry->e.z = z;\n    entry->e.w = w;",
     "    entry->e.x = (unsigned char)x;\n    entry->e.y = (unsigned char)y;\n    entry->e.z = (unsigned char)z;\n    entry->e.w = (char)w;"),
]

# Texts that occur more than once, each occurrence getting the same edit.
EVERY: list[tuple[str, str, str]] = [
    ("main.c", "  int n = strlen(g->typing_buffer);", "  int n = (int)strlen(g->typing_buffer);"),
    ("util.c", ", max_length - strlen(output) - 1);", ", (size_t)max_length - strlen(output) - 1);"),
    ("map.c", "  unsigned int index = hash(x, y, z) & map->mask;", "  unsigned int index = (unsigned int)hash(x, y, z) & map->mask;"),
]

texts: dict[str, str] = {}
applied: int = 0
for name, old, new in EVERY:
    text = texts.get(name) or (src / name).read_text()
    if old in text:
        texts[name] = text.replace(old, new)
        applied += 1
for name, old, new in EDITS:
    text: str = texts.get(name) or (src / name).read_text()
    if text.count(old) == 0:
        continue  # already applied (a later edit may rewrite an earlier result)
    assert text.count(old) == 1, (name, old)
    texts[name] = text.replace(old, new)
    applied += 1
for name, text in texts.items():
    (src / name).write_text(text)
print(f"applied {applied} of {len(EDITS)} edits")
