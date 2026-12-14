#version 450
#extension GL_GOOGLE_include_directive : require
#include "constants.glsl"

layout(set = 0, binding = 1) uniform sampler2D sky_sampler;

layout(location = 0) in vec2 fragment_uv;

layout(location = 0) out vec4 fragColor;

void main() {
    fragColor = texture(sky_sampler, vec2(constants.timer, fragment_uv.t));
}
