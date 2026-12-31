#version 450

// BLACK's two-stage weapon program. Keep the original texture bindings,
// vertex lighting and fog so other scene observers can still relight it.
layout(location = 0) in vec4 diffuse;
layout(location = 4) in vec4 uv;
layout(location = 5) in vec4 sphere;
layout(location = 8) in vec4 haze;
layout(set = 0, binding = 2) uniform sampler2D finish;
layout(set = 0, binding = 3) uniform sampler2D environment;
layout(set = 1, binding = 1, std140) uniform FragmentConstants
{
    layout(offset = 288) vec4 fog;
};
layout(location = 0) out vec4 colour;

void main()
{
    vec4 base = textureProj(finish, uv);
    vec3 reflection = textureProj(environment, sphere).rgb * base.a;
    // BLACK adds the reflection to a full diffuse contribution. Normalize
    // the two weights continuously, including filtered edges of the coat.
    vec3 lit = (base.rgb * clamp(diffuse.rgb, 0., 1.) + reflection) / (1. + base.a);
    colour = vec4(mix(fog.rgb, lit, clamp(haze.x, 0., 1.)), 1.);
}
