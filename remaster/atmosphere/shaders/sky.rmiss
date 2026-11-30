#version 460
#extension GL_EXT_ray_tracing : require

// RTPrimaryRaysPass keeps binding 3 as the existing sampler-only descriptor.
// binding 7 is a sampled image added for the atmosphere sky-view LUT.
layout(binding = 3, set = 0) uniform sampler sky_view_sampler;
layout(binding = 7, set = 0) uniform texture2D sky_view_lut;
layout(binding = 4, set = 0) uniform SkyCfg
{
    vec4 sunDir;
    vec4 sunColor;
    vec4 horizonColor;
    vec4 skyColor;
    vec4 ambientColor;
} sky_cfg;

layout(location = 0) rayPayloadInEXT vec3 hitValue;

vec2 sky_view_uv(vec3 direction)
{
    vec3 d = normalize(direction);
    float longitude = atan(d.y, d.x);
    float latitude = asin(clamp(d.z, -1.0, 1.0));
    float v = 0.5 + 0.5 * sign(latitude) * sqrt(abs(latitude) / (0.5 * 3.14159265359));
    return vec2(0.5 + 0.5 * longitude / 3.14159265359, clamp(v, 0.0, 1.0));
}

vec3 sun_disk(vec3 view_dir, vec3 sun_dir, vec3 color)
{
    const float radius = 0.00465;
    if (sun_dir.z <= 0.0) return vec3(0.0);
    float c = dot(normalize(view_dir), normalize(sun_dir));
    float edge = cos(radius);
    float limb = clamp((c - edge) / (1.0 - edge), 0.0, 1.0);
    return color * limb * (0.65 + 0.35 * limb);
}

void main()
{
    vec3 view_dir = normalize(gl_WorldRayDirectionEXT);
    vec2 uv = sky_view_uv(view_dir);
    vec3 sky = textureLod(sampler2D(sky_view_lut, sky_view_sampler), uv, 0.0).rgb;
    // The LUT intentionally excludes the small disk; keep the existing SA
    // timecycle sun color as an additive art-direction control.
    hitValue = sky + sun_disk(view_dir, normalize(sky_cfg.sunDir.xyz), sky_cfg.sunColor.rgb);
}
