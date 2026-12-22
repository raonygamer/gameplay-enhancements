#version 450

layout(set = 0, binding = 2) uniform sampler2D grain;
layout(location = 0) in vec2 plane;
layout(location = 1) flat in vec4 shot;
layout(location = 2) in float back;
layout(location = 3) flat in uint rim;
layout(location = 0) out vec4 color;

void main()
{
    if (rim == 0u)
    {
        // A recessed slot. The moving bolt and receiver clip this plane.
        vec4 noise = textureLod(grain, shot.xy + plane * vec2(.056, .016), 0.);
        float band = plane.y + .38 * (noise.x - .5);
        float taper = 1. - smoothstep(.12, .98, abs(plane.x));
        float glow = exp2(-5. * band * band) * taper * (.35 + .65 * noise.z);
        color = vec4(vec3(1., .36, .08) * shot.w * glow, 0.);
        return;
    }

    // Work around the actual circular rim, in millimetres. The top strap and
    // lower frame leave only the arcs beside the firing chamber exposed.
    vec2 p = plane * vec2(34., 28.);
    float radius = length(p);
    vec2 radial = p / max(.01, radius);
    if (back >= 0.)
    {
        // Subdued reflection all the way around the lip, strongest at the top.
        float light = (.34 + .10 * radial.y) * exp2(-.28 * back) * (1. - smoothstep(7., 11.5, back));
        color = vec4(vec3(1., .47, .16) * shot.w * light, 0.);
        return;
    }

    float distance = radius - 18.9;
    float sector = abs(radial.y - .62);
    vec2 uv = vec2(radial.y, distance * .027);
    vec4 a = textureLod(grain, shot.xy + uv * vec2(.086, .052) + sign(p.x) * .37, 0.);
    vec4 b = textureLod(grain, shot.yz + uv * vec2(.29, .19) + .009 * a.xw, 0.);
    float leak = smoothstep(-1.2, .15, distance) * (1. - smoothstep(.085, .36, sector + .09 * (a.w - .5)));
    float seam = exp2(-.65 * distance * distance);
    float stream = smoothstep(.27, .77, .68 * a.z + .32 * b.w);
    float edge = 2.8 + 6.5 * stream + 2.2 * (b.y - .5);
    float gas = (1. - smoothstep(.2, edge, distance)) * (.27 + .55 * stream);
    vec3 hot = vec3(1., .62, .26) * seam * (.52 + .48 * a.x);
    vec3 fringe = vec3(1., .31, .055) * gas * (.44 + .56 * b.x);
    color = vec4((hot + fringe) * shot.w * leak, 0.);
}
