#version 450

layout(set = 1, binding = 0, std140) uniform Gap
{
    vec4 origin;
    vec4 lateral;
    vec4 vertical;
    vec4 axial;
    vec4 pulse;
};
layout(location = 0) out vec2 plane;
layout(location = 1) flat out vec4 shot;
layout(location = 2) out float back;

void main()
{
    const vec2 corners[] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1),
                                  vec2(-1, 1), vec2(1, -1), vec2(1, 1));
    // The first quad spans the gap. The two strips follow Pistol_Magazine's
    // front chamfer and the first few millimetres of the cylinder wall.
    plane = corners[gl_VertexIndex % 6];
    back = -1.;
    if (gl_VertexIndex >= 6)
    {
        const float depth[] = float[](.28, 1.64, 11.5);
        const float radius[] = float[](19.05, 20.25, 20.25);
        int face = gl_VertexIndex / 6 - 1;
        vec2 corner = plane * .5 + .5;
        int ring = face / 32 + int(corner.y);
        float angle = (float(face % 32) + corner.x) * (6.2831853 / 32.);
        plane = vec2(cos(angle), sin(angle)) * radius[ring] / vec2(34., 28.);
        back = depth[ring];
    }
    vec4 clip = origin + plane.x * lateral + plane.y * vertical + max(back, 0.) * axial;
    gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);
    shot = pulse;
}
