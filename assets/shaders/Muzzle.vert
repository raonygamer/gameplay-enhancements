#version 450

layout(set = 1, binding = 0, std140) uniform Projection
{
    vec4 origin;
    vec4 shape;
    vec4 pulse;
};

layout(location = 0) out vec2 plane;
layout(location = 1) flat out vec4 barrel;
layout(location = 2) flat out vec4 shot;

void main()
{
    const vec2 corners[] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1),
                                  vec2(-1, 1), vec2(1, -1), vec2(1, 1));
    plane = corners[gl_VertexIndex];
    gl_Position = vec4(origin.xy + plane * shape.xy * vec2(1, -1), origin.z, 1);
    barrel = vec4(shape.zw, origin.w, length(shape.zw));
    shot = pulse;
}
