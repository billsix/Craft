#version 450
#extension GL_GOOGLE_include_directive : require
#include "constants.glsl"

layout(set = 0, binding = 0) uniform sampler2DArray block_sampler;
layout(set = 0, binding = 1) uniform sampler2D sky_sampler;

layout(location = 0) in vec2 fragment_uv;
layout(location = 1) flat in float layer;
layout(location = 2) in float fragment_ambient_occlusion;
layout(location = 3) in float fragment_light;
layout(location = 4) in float fog_factor;
layout(location = 5) in float fog_height;
layout(location = 6) in float diffuse;

layout(location = 0) out vec4 fragColor;

// shaders/block_fragment.glsl, with its uniforms read from the push constants.
void main() {
    // The atlas marks holes with magenta, loaded as alpha 0.
    vec4 texel = texture(block_sampler, vec3(fragment_uv, layer));
    if (texel.a < 0.5) {
        discard;
    }
    vec3 color = texel.rgb;
    bool cloud = color == vec3(1.0, 1.0, 1.0);
    if (cloud && bool(constants.ortho)) {
        discard;
    }
    float df = cloud ? 1.0 - diffuse * 0.2 : diffuse;
    float ambient_occlusion = cloud ? 1.0 - (1.0 - fragment_ambient_occlusion) * 0.2 : fragment_ambient_occlusion;
    if (bool(constants.enable_ambient_occlusion))
        ambient_occlusion = min(1.0, ambient_occlusion + fragment_light);
    else
        ambient_occlusion = 1.0;
    df = min(1.0, df + fragment_light);
    float value = min(1.0, constants.daylight + fragment_light);
    vec3 light_color = vec3(value * 0.3 + 0.2);
    vec3 ambient = vec3(value * 0.3 + 0.2);
    vec3 light = ambient + light_color * df;
    color = clamp(color * light * ambient_occlusion, vec3(0.0), vec3(1.0));
    vec3 sky_color = vec3(texture(sky_sampler, vec2(constants.timer, fog_height)));
    color = mix(color, sky_color, fog_factor);
    fragColor = vec4(color, 1.0);
}
