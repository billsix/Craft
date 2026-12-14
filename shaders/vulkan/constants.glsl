// The values the OpenGL shaders take as uniforms, as one push-constant block
// that every Vulkan pipeline shares; Vulkan_Constants in vulkan_render.c has
// the same layout.
layout(push_constant) uniform Constants {
    mat4 matrix;
    vec3 camera;
    float fog_distance;
    float timer;
    float daylight;
    int ortho;
    int enable_ambient_occlusion;
} constants;

// Craft's matrices map depth to [-1, 1], as OpenGL does; Vulkan clips to
// [0, 1].
vec4 vulkan_depth(vec4 position) {
    return vec4(position.xy, 0.5 * (position.z + position.w), position.w);
}
