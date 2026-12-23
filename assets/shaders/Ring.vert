#version 450

layout(set = 1, binding = 0, std140) uniform Optic
{
    vec4 center;
    vec4 lateral;
    vec4 vertical;
    vec4 eye;
    vec4 aperture;
};
layout(location = 0) out vec2 plane;
layout(location = 1) flat out vec4 view;
layout(location = 2) flat out vec4 lens;

void main()
{
    const vec2 corners[] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1),
                                  vec2(-1, 1), vec2(1, -1), vec2(1, 1));
    vec2 corner = corners[gl_VertexIndex];
    vec4 clip = center + lateral * corner.x + vertical * corner.y;
    gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);
    plane = corner * aperture.xy;
    view = eye;
    lens = aperture;
}
