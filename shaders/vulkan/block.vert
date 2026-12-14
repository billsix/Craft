#version 450
#extension GL_GOOGLE_include_directive : require
#include "constants.glsl"

layout(location = 0) in vec4 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 uv;

layout(location = 0) out vec2 fragment_uv;
layout(location = 1) flat out float layer;
layout(location = 2) out float fragment_ambient_occlusion;
layout(location = 3) out float fragment_light;
layout(location = 4) out float fog_factor;
layout(location = 5) out float fog_height;
layout(location = 6) out float diffuse;

const float pi = 3.14159265;
const vec3 light_direction = normalize(vec3(-1.0, 1.0, -1.0));

// shaders/block_vertex.glsl, with its uniforms read from the push constants.
void main() {
    gl_Position = vulkan_depth(constants.matrix * position);
    // uv.xy is a coordinate in the 16 by 16 tile atlas, kept a little inside
    // its tile; the texture is an array with one layer per tile.
    vec2 tile = floor(uv.xy * 16.0);
    fragment_uv = uv.xy * 16.0 - tile;
    layer = tile.x + tile.y * 16.0;
    fragment_ambient_occlusion = 0.3 + (1.0 - uv.z) * 0.7;
    fragment_light = uv.w;
    diffuse = max(0.0, dot(normal, light_direction));
    if (bool(constants.ortho)) {
        fog_factor = 0.0;
        fog_height = 0.0;
    }
    else {
        float camera_distance = distance(constants.camera, vec3(position));
        fog_factor = pow(clamp(camera_distance / constants.fog_distance, 0.0, 1.0), 4.0);
        float dy = position.y - constants.camera.y;
        float dx = distance(position.xz, constants.camera.xz);
        fog_height = (atan(dy, dx) + pi / 2) / pi;
    }
}
