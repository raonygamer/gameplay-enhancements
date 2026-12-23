#version 450

layout(set = 0, binding = 2) uniform sampler2D grain;
layout(set = 0, binding = 3) uniform sampler2D collector;
layout(set = 1, binding = 1, std140) uniform Composition { uint layer; };
const uint Window = 1u;
const uint Reticle = 2u;
layout(location = 0) in vec2 plane;
layout(location = 1) flat in vec4 view;
layout(location = 2) flat in vec4 lens;
layout(location = 0) out vec4 color;

float clearance(vec2 at)
{
    vec2 side = lens.xy - abs(at);
    return min(min(side.x, side.y), (side.x + side.y - lens.w) * .707107);
}

// Thin scuffs in the coating, tapered at both ends and filtered at distance.
float scuff(vec2 p, vec2 direction, float halfLength, float pixel)
{
    float along = dot(p, direction) / halfLength;
    float across = abs(dot(p, vec2(-direction.y, direction.x)));
    return max(0., 1. - along * along) * max(0., 1. - across / pixel);
}

void main()
{
    // Only the collimated markings need a clear line through both openings.
    vec2 ray = (view.xy + plane) / view.z;
    float px = max(length(dFdx(ray)), length(dFdy(ray)));
    float pixel = max(.00001, px * view.z);
    float rear = clearance(plane);
    float front = lens.y - length(plane + ray * lens.z);
    vec4 field = textureLod(collector, vec2(.5), 0.);
    float day = field.a > .5 ? smoothstep(.065, .22, field.r) : smoothstep(.09, .31, view.w);

    float through = smoothstep(0., pixel * (1. + lens.z / view.z), front);
    float edge = smoothstep(0., pixel, rear);
    float shade = 0.;
    vec3 glass = vec3(0.);
    if (layer != Reticle)
    {
        // The wipe pattern, dust and scratches stay on the rear glass. Fade
        // the fine detail below a pixel instead of letting it sparkle at the hip.
        vec2 p = plane / lens.xy;
        vec4 film = textureLod(grain, p * vec2(.045, .028) + .35, 0.);
        vec2 uv = mat2(.86, .51, -.51, .86) * (p * vec2(.48, .35));
        vec4 specks = textureLod(grain, uv + .5, 0.);
        float rim = 1. - smoothstep(0., .0024, rear);
        float dirt = smoothstep(.75, .98, specks.x) * (.18 + .82 * rim) * (.36 + film.w);
        float width = max(.006, pixel / lens.y);
        float scratches = scuff(p - vec2(.52, .48), vec2(.89, .456), .27, width)
                        + scuff(p - vec2(.67, .49), vec2(.918, .397), .13, width)
                        + scuff(p + vec2(.66, .29), vec2(.54, -.842), .21, width);
        float wear = min(1., .000046 / pixel) * (dirt + .23 * scratches);

        // A coated window picks up a broad sky reflection that shifts with
        // the eye. The seal shades its edges and catches a thin green glint.
        float oblique = smoothstep(.05, .42, length(view.xy) / view.z);
        float band = dot(p, vec2(-.43, .84)) + dot(ray, vec2(-3., 6.)) + .08 * (film.y - .5);
        float sky = smoothstep(.03, .72, band);
        float sheen = exp2(-48. * (band - .56) * (band - .56));
        float seal = 1. - smoothstep(.00004, .00012 + pixel, abs(rear - .00029));
        seal *= .38 + .62 * smoothstep(-.58, .62, band + .3 * (film.x - .5));
        float light = .15 + .85 * day;
        shade = .28 + .12 * rim + .11 * oblique + .07 * (film.x - .5) + .19 * wear;
        glass = vec3(.009, .023, .023) + vec3(.035, .065, .083) * (.47 * sky + .44 * sheen + .53 * oblique);
        glass += vec3(.032, .062, .055) * seal + vec3(.14, .13, .105) * wear;
        glass *= light * (.92 + .16 * film.z);

        shade = mix(.96, shade, through);
        if (layer == Window)
        {
            color = vec4(glass, shade) * edge;
            return;
        }
    }

    // Resolve the two rings and the open T as slightly diffused marks.
    float radius = length(ray);
    float outer = abs(radius - .02618) - max(.00059, px * .57);
    float inner = abs(radius - .00291) - max(.00029, px * .45);
    float center = radius - max(.00051, px * .78);
    float daylight = min(outer, min(inner, center));
    vec2 a = abs(ray);
    float bars = max(max(.0033 - a.x, a.x - .02618), a.y - .001);
    float stem = max(max(ray.y + .0033, -ray.y - .02618), a.x - .001);
    float night = min(bars, stem);
    float blur = max(.00047, .77 * px);
    float rings = (1. - smoothstep(-blur, blur, daylight)) * smoothstep(.04, .58, day);
    float tritium = (1. - smoothstep(-blur, blur, night)) * (1. - smoothstep(.42, .96, day));
    float scatter = 1. - smoothstep(0., 4. * blur, daylight);
    shade += (1. - shade) * .53 * day * through * scatter;
    vec4 pane = mix(vec4(glass, shade), vec4(.63, .63, .63, 1.), rings * through * .9);
    color = mix(pane, vec4(.50, .19, .065, 1.), tritium * through * .9) * edge;
}
