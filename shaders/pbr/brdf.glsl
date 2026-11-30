#extension GL_GOOGLE_include_directive : enable
#ifndef GTA_RH_PBR_BRDF_GLSL
#define GTA_RH_PBR_BRDF_GLSL
#include "pbr_shared.h"

float pbr_saturate(float x) { return clamp(x, 0.0, 1.0); }
float pbr_roughness(float x) { return max(PBR_MIN_ROUGHNESS, pbr_saturate(x)); }
float pbr_alpha(float x) { float r = pbr_roughness(x); return r * r; }
float pbr_safe_sqrt(float x) { return sqrt(max(x, 0.0)); }
vec3 pbr_safe_normalize(vec3 v) { float l2 = dot(v, v); return l2 > 1.0e-12 ? v * inversesqrt(l2) : vec3(0.0, 0.0, 1.0); }

float pbr_ggx_ndf(float no_h, float roughness)
{
    float a = pbr_alpha(roughness);
    float n = pbr_saturate(no_h);
    float d = n * n * (a - 1.0) + 1.0;
    return a / (PBR_PI * d * d);
}
float pbr_ggx_lambda(float no_x, float roughness)
{
    float n = min(1.0, max(no_x, PBR_EPSILON));
    float a = pbr_alpha(roughness);
    float tan2 = (1.0 - n * n) / (n * n);
    return 0.5 * (-1.0 + pbr_safe_sqrt(1.0 + a * tan2));
}
float pbr_smith_g2_correlated(float no_v, float no_l, float roughness)
{
    return 1.0 / (1.0 + pbr_ggx_lambda(no_v, roughness) + pbr_ggx_lambda(no_l, roughness));
}
float pbr_smith_g1(float no_v, float roughness) { return 1.0 / (1.0 + pbr_ggx_lambda(no_v, roughness)); }
vec3 pbr_fresnel_schlick(float vo_h, vec3 f0)
{
    float f = pow(1.0 - pbr_saturate(vo_h), 5.0);
    return f0 + (vec3(1.0) - f0) * f;
}
vec3 pbr_f0(vec3 albedo, float metalness)
{
    return mix(vec3(0.04), albedo, pbr_saturate(metalness));
}

vec3 pbr_lambert(vec3 albedo) { return albedo / PBR_PI; }
vec3 pbr_burley(vec3 albedo, float no_v, float no_l, float vo_h, float roughness)
{
    float fd90 = 0.5 + 2.0 * vo_h * vo_h * pbr_roughness(roughness);
    float fv = 1.0 + (fd90 - 1.0) * pow(1.0 - pbr_saturate(no_v), 5.0);
    float fl = 1.0 + (fd90 - 1.0) * pow(1.0 - pbr_saturate(no_l), 5.0);
    return albedo * (fv * fl / PBR_PI);
}

/* Fdez-Agüera, JCGT 8(1), 2019. E_ss is the directional single-scatter
 * albedo supplied by the split-sum LUT (or this conservative fit). */
vec3 pbr_energy_compensation(vec3 f0, float single_scatter_energy)
{
    float ess = pbr_saturate(single_scatter_energy);
    float missing = 1.0 - ess;
    float favg = (f0.r + f0.g + f0.b) / 3.0;
    float multi = favg * missing / (1.0 - favg * missing + PBR_EPSILON);
    return vec3(1.0 + multi);
}
float pbr_specular_occlusion(float no_v, float ao, float roughness)
{
    /* Jimenez et al. style visibility term; never darkens a perfect view. */
    float exponent = 1.0 + 4.0 * pbr_roughness(roughness);
    return pbr_saturate(pow(max(no_v, 0.0) + ao, exponent) - 1.0 + ao);
}
vec3 pbr_decode_bc5(vec2 packed_xy)
{
    vec2 xy = packed_xy * 2.0 - 1.0;
    return pbr_safe_normalize(vec3(xy, pbr_safe_sqrt(1.0 - dot(xy, xy))));
}

vec3 pbr_specular_brdf(vec3 albedo, float metallic, float roughness, vec3 view, vec3 light, float single_scatter_energy)
{
    vec3 half_vector = pbr_safe_normalize(view + light);
    float no_v = pbr_saturate(view.z);
    float no_l = pbr_saturate(light.z);
    float no_h = pbr_saturate(half_vector.z);
    float vo_h = pbr_saturate(dot(view, half_vector));
    vec3 f = pbr_fresnel_schlick(vo_h, pbr_f0(albedo, metallic));
    float d = pbr_ggx_ndf(no_h, roughness);
    float g = pbr_smith_g2_correlated(no_v, no_l, roughness);
    return f * (d * g / max(4.0 * no_v * no_l, PBR_EPSILON)) *
           pbr_energy_compensation(pbr_f0(albedo, metallic), single_scatter_energy);
}

/* Heitz, JCGT 7(4), 2018: exact isotropic GGX visible-normal sampling. */
vec3 pbr_sample_ggx_vndf(vec3 view, float roughness, vec2 xi)
{
    float a = pbr_roughness(roughness);
    vec3 stretched_view = pbr_safe_normalize(vec3(a * view.x, a * view.y, max(view.z, 0.0)));
    float lensq = dot(stretched_view.xy, stretched_view.xy);
    vec3 tangent_x = lensq > PBR_EPSILON ? vec3(-stretched_view.y, stretched_view.x, 0.0) / sqrt(lensq) : vec3(1.0, 0.0, 0.0);
    vec3 tangent_y = cross(stretched_view, tangent_x);
    float radius = sqrt(pbr_saturate(xi.x));
    float phi = 2.0 * PBR_PI * xi.y;
    float disk_x = radius * cos(phi);
    float disk_y = radius * sin(phi);
    float blend = 0.5 * (1.0 + stretched_view.z);
    disk_y = mix(sqrt(1.0 - disk_x * disk_x), disk_y, blend);
    float disk_z = pbr_safe_sqrt(1.0 - disk_x * disk_x - disk_y * disk_y);
    vec3 hemisphere = tangent_x * disk_x + tangent_y * disk_y + stretched_view * disk_z;
    return pbr_safe_normalize(vec3(a * hemisphere.x, a * hemisphere.y, max(0.0, hemisphere.z)));
}
float pbr_vndf_pdf(vec3 view, vec3 half_vector, float roughness)
{
    float no_v = pbr_saturate(view.z);
    float no_h = pbr_saturate(half_vector.z);
    float vo_h = pbr_saturate(dot(view, half_vector));
    if (no_v <= PBR_EPSILON || no_h <= PBR_EPSILON || vo_h <= PBR_EPSILON) return 0.0;
    return pbr_ggx_ndf(no_h, roughness) * pbr_smith_g1(no_v, roughness) * vo_h / no_v;
}
float pbr_reflection_pdf(vec3 view, vec3 half_vector, float roughness)
{
    return pbr_vndf_pdf(view, half_vector, roughness) / max(4.0 * abs(dot(view, half_vector)), PBR_EPSILON);
}
#endif
