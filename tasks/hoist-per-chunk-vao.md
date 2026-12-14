# Hoist the per-chunk VAO to init time (done 2026-12-14)

Rung 1 of `tasks/reference/opengl-draw-overhead-and-azdo.md`. `gl_render_chunk` had
created and deleted a vertex array object for every chunk every frame (~2,400 times a
frame at `render_radius` 24), re-enabling the 3 attributes each time.

Now `gl_initiliaze_global_state` creates one `chunk_vertex_array` and enables the
position, normal and uv attributes on it once. Per chunk, `gl_render_chunk` binds the
VAO and the chunk VBO, sets the 3 attribute pointers and draws. The magic numbers are
named: `CHUNK_VERTEX_FLOATS`, `CHUNK_NORMAL_OFFSET`, `CHUNK_UV_OFFSET`,
`VERTICES_PER_FACE`.

Decision: the GL 3.3 form, not `glVertexAttribFormat` + `glBindVertexBuffer`. The game
falls back to a 3.3 context (`main.c`), and those calls need 4.3. Because an attribute
pointer records the buffer bound when it is set, the pointers stay per chunk.

The other draw paths (text, players, sky, lines) still make a VAO per call; they run a
few times a frame, not per chunk, and were left alone.

Verification (William Emerison Six's batch authorization, 2026-12-14): built in the
`craft` image and rendered headless under Xvfb with Mesa llvmpipe, before and after. The
two 1024×768 frames differed in 16 pixels, the fps counter. The format gate passed in a
freshly built image.
