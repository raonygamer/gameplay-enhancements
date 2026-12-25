#version 450

layout(set = 1, binding = 0, std140) uniform Vent
{
    vec4 origin;
    vec4 lateral;
    vec4 vertical;
    vec4 axial;
    vec4 pulse;
    uint segments;
};
layout(location = 0) out vec2 plane;
layout(location = 1) flat out vec4 shot;
layout(location = 2) out float back;
layout(location = 3) flat out uint rim;

void main()
{
    const vec2 corners[] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1),
                                  vec2(-1, 1), vec2(1, -1), vec2(1, 1));
    // The first quad spans the gap. The two strips follow Pistol_Magazine's
    // front chamfer and the first few millimetres of the cylinder wall.
    rim = segments;
    plane = corners[gl_VertexIndex % 6];
    back = -1.;
    if (gl_VertexIndex >= 6)
    {
        const float depth[] = float[](.28, 1.64, 11.5);
        const float radius[] = float[](19.05, 20.25, 20.25);
        int face = gl_VertexIndex / 6 - 1;
        vec2 corner = plane * .5 + .5;
        int sides = int(segments);
        int ring = face / sides + int(corner.y);
        float angle = (float(face % sides) + corner.x) * (6.2831853 / float(sides));
        plane = vec2(cos(angle), sin(angle)) * radius[ring] / vec2(34., 28.);
        back = depth[ring];
    }
    vec4 clip = origin + plane.x * lateral + plane.y * vertical + max(back, 0.) * axial;
    gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);
    shot = pulse;
}
