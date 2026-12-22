#version 450

layout(set = 0, binding = 2) uniform sampler2D grain;
layout(location = 0) in vec2 plane;
layout(location = 1) flat in vec4 barrel;
layout(location = 2) flat in vec4 shot;
layout(location = 0) out vec4 color;

const vec3 hot = vec3(1.0, .82, .54);
const vec3 gold = vec3(1.0, .42, .08);

float bell(float x)
{
    return exp2(-x * x);
}

vec4 noise4(vec2 p)
{
    return textureLod(grain, p / 128., 0.) - .5;
}

void main()
{
    // The title advances the flash before drawing it. Short profiles end at stage one.
    float late = step(1.5, shot.w);
    float t = .16 + .14 * shot.w;
    vec2 dir = barrel.xy;
    vec2 drift = dir * (.49 + .21 * late) + vec2(0., .043 * late);
    vec2 p = plane - drift;
    float radius = length(plane);
    vec2 flow = plane - dir * t;
    vec2 seed = shot.xy * 128.;
    vec4 a = noise4(flow * 5.4 + seed);
    vec4 b = noise4(flow * 12.6 + 1.25 * a.yz - seed.yx);
    vec2 warp = .19 * a.yz + .083 * b.wx;
    vec4 c = noise4((flow + warp) * 24. + seed);
    vec4 d = noise4(flow * 57. + .9 * c.xy - seed);
    vec4 e = noise4(flow * 120. + d.zw + seed);
    float turbulence = a.x + .57 * b.x + .30 * c.w + .17 * d.w + .085 * e.w;
    float lace = b.z + .62 * c.x + .38 * d.z + .20 * e.y;
    float edge = c.z + .55 * d.y + .25 * e.x;

    // Primary jet and the brighter, expanded disk just beyond the crown.
    float along = clamp(dot(plane, dir) / max(.001, dot(dir, dir)), 0., .38);
    float jet = length(plane - dir * along) / (.04 + .16 * along);
    float core = bell(jet) * (1. - smoothstep(.12, .4, along));
    float ring = length(plane - .29 * dir) + .022 * edge;
    vec3 primary = hot * (3.4 * core + .81 * bell(radius * 6.8));
    vec3 intermediate = gold * (1.9 * bell(ring * 7.) + .62 * bell((ring - .138) * 34.));

    // A projected turbulent shell with long coherent folds along the divergent gas paths.
    vec2 q = p + warp * .62;
    vec2 ray = q * inversesqrt(dot(q, q) + .007);
    vec4 fan = noise4(ray * 3.6 + seed + .45 * b.yz);
    vec4 strands = noise4(ray * 9.7 - seed + .39 * fan.zw);
    float lobes = fan.x + .49 * strands.x + .22 * c.y;
    float stretch = dot(q, dir);
    float r = sqrt(max(0., dot(q, q) - 1.73 * stretch * stretch));
    float front = (.30 + .14 * lobes - r) * 6. + 1.03 * turbulence + .48 * lace;
    float fill = smoothstep(.05, .92, front);
    float rim = bell((front - .18) * 4.6);
    float veins = smoothstep(.13, .62, fan.y + .49 * strands.w + .32 * lace);
    float sheet = bell((.47 * front - .17 + .45 * lace + .21 * edge) * 10.);
    float heat = clamp(.94 - 1.65 * r + .48 * turbulence + .38 * lobes + .36 * veins - .25 * late, 0., 1.);
    vec3 tint = mix(vec3(1., .17, .014), gold, smoothstep(0., .56, heat));
    tint = mix(tint, hot, smoothstep(.52, .93, heat));
    vec3 secondary = tint * (.48 * fill + .35 * rim + .91 * veins * fill + sheet * (.25 + 1.8 * veins))
                   * (.76 + 2.5 * heat * heat);

    // Cool residue and a few thin incandescent streaks. Their angles stay fixed across stages.
    float smoke = smoothstep(-.93, .58, front) * clamp(.52 + turbulence + .55 * edge, 0., 1.);
    float angle = atan(p.y, p.x + .00001) * 2.54648 + shot.z * 16.;
    vec4 streak = noise4(vec2(floor(angle), 0.) + seed);
    float spark = bell((fract(angle) - .5 - .7 * streak.x) * 60.) *
                  bell((length(p) - .45 - .31 * streak.y - late * .05) * 31.) * step(.19, streak.w);
    float glow = bell(radius * 2.8) + .63 * bell(length(p) * 2.5);
    vec3 light = (primary + intermediate) * (1. - .93 * late) + secondary + gold * (spark * 2. + .22 * glow);
    float mask = 1. - smoothstep(.72, .99, radius);
    float strength = barrel.z * (2.18 - .16 * late);
    float opacity = mask * smoke * min(1., barrel.z * 5.1) * (.09 + .15 * late);
    vec3 residual = mix(vec3(.50, .32, .19), vec3(.26, .26, .28), late);
    color = vec4(mask * (1. - exp2(-light * strength)) + opacity * residual, opacity);
}
