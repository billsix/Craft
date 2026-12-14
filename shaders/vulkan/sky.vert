#version 450
#extension GL_GOOGLE_include_directive : require
#include "constants.glsl"

layout(location = 0) in vec4 position;
layout(location = 2) in vec2 uv;

layout(location = 0) out vec2 fragment_uv;

void main() {
    gl_Position = vulkan_depth(constants.matrix * position);
    fragment_uv = uv;
}
