#version 450

layout(location = 0) in vec2 plane;
layout(location = 1) flat in vec4 view;
layout(location = 2) flat in vec4 lens;
layout(location = 0) out vec4 color;

float clearance(vec2 at)
{
    vec2 side = lens.xy - abs(at);
    return min(min(side.x, side.y), (side.x + side.y - lens.w) * .707107);
}

void main()
{
    // Rays parallel to the tube hit the same marking from anywhere in
    // the exit pupil. A translated eye sees it slide across the glass.
    vec2 ray = (view.xy + plane) / view.z;
    float edge = min(clearance(plane), clearance(plane + ray * lens.z));
    float px = max(length(dFdx(ray)), length(dFdy(ray)));
    float radius = length(ray);
    float day = smoothstep(.09, .31, view.w);

    // Two white rings and a fine dot. Keep small features legible when
    // the render scale drops below one pixel per stroke.
    float outer = abs(radius - .02618) - max(.00075, px * .60);
    float inner = abs(radius - .00291) - max(.00032, px * .44);
    float center = radius - max(.00051, px * .78);
    float daylight = min(outer, min(inner, center));
    vec2 a = abs(ray);
    float bars = max(max(.003 - a.x, a.x - .017), a.y - .00075);
    float stem = max(max(ray.y + .003, -ray.y - .019), a.x - .00075);
    float night = min(bars, stem);
    float ink = mix(1. - smoothstep(-.5 * px, .5 * px, night),
                    1. - smoothstep(-.5 * px, .5 * px, daylight), day);
    float rim = 1. - smoothstep(0., .002, edge);
    float shade = .21 + .21 * rim + .42 * (1. - smoothstep(.35 * px, 1.9 * px, daylight)) * day;
    vec3 glass = vec3(.035, .085, .084) * shade;
    vec3 mark = mix(vec3(.32, .92, .57), vec3(1., .985, .89), day);
    float coverage = smoothstep(0., max(.00001, px * view.z), edge);
    color = mix(vec4(glass, shade), vec4(mark, 1.), ink) * coverage;
}
