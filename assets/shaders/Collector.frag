#version 450

layout(set = 0, binding = 2) uniform sampler2D scene;
layout(location = 0) out vec4 color;

void main()
{
    // Meter the forward field above and beside the housing. Limit the
    // influence of isolated highlights such as lamps and tracer rounds.
    float light = 0.;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 8; ++x)
        {
            vec2 uv = vec2(.15 + .10 * x, .12 + .11 * y);
            if (y >= 2 && (x == 3 || x == 4))
                continue;
            vec3 sampleColor = textureLod(scene, uv, 0.).rgb;
            light += min(.50, dot(sampleColor, vec3(.21, .72, .07)));
        }
    color = vec4(light / 28., 0., 0., 1.);
}
