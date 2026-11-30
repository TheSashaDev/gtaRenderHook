#ifndef GTA_RH_PBR_SHARED_H
#define GTA_RH_PBR_SHARED_H

/* This file is intentionally dual-use.  The GLSL preprocessor leaves the
 * C++ branch out; C++ sees no GLSL tokens and GLSL sees no C++ tokens. */
#ifdef __cplusplus
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <limits>
#include <type_traits>

namespace pbr
{
constexpr float kPi = 3.14159265358979323846F;
constexpr float kMinRoughness = 0.045F;
constexpr float kMinDenominator = 1.0e-6F;

struct Vec3
{
    float x;
    float y;
    float z;
    constexpr Vec3 operator+( const Vec3 &b ) const { return { x + b.x, y + b.y, z + b.z }; }
    constexpr Vec3 operator-( const Vec3 &b ) const { return { x - b.x, y - b.y, z - b.z }; }
    constexpr Vec3 operator-() const { return { -x, -y, -z }; }
    constexpr Vec3 operator*( float s ) const { return { x * s, y * s, z * s }; }
    constexpr Vec3 operator/( float s ) const { return { x / s, y / s, z / s }; }
};
constexpr Vec3 operator*( float s, const Vec3 &v ) { return v * s; }
constexpr float dot( const Vec3 &a, const Vec3 &b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross( const Vec3 &a, const Vec3 &b ) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline float length( const Vec3 &v ) { return std::sqrt( dot( v, v ) ); }
inline Vec3 normalize( const Vec3 &v )
{
    const float l = length( v );
    return l > kMinDenominator ? v / l : Vec3{ 0.0F, 0.0F, 1.0F };
}
inline float saturate( float x ) { return (std::max)( 0.0F, (std::min)( 1.0F, x ) ); }
inline float safe_sqrt( float x ) { return std::sqrt( (std::max)( 0.0F, x ) ); }
inline float clamp_roughness( float r ) { return (std::max)( kMinRoughness, saturate( r ) ); }
inline float clamp_alpha( float r ) { const float a = clamp_roughness( r ); return a * a; }

/* std430: four texture indices followed by two vec4-equivalent groups. */
struct MaterialGpu
{
    std::int32_t albedo_tex = -1;
    std::int32_t normal_tex = -1;
    std::int32_t orm_tex = -1;
    std::int32_t height_tex = -1;
    std::int32_t spec_tex = -1;
    float roughness = 0.5F;
    float metallic = 0.0F;
    float ao = 1.0F;
    float normal_strength = 1.0F;
    float height_scale = 0.05F;
    float emissive_strength = 0.0F;
    float flags = 0.0F;
    float padding = 0.0F;
    float reserved[3] = { 0.0F, 0.0F, 0.0F };
};
static_assert( sizeof( MaterialGpu ) == 64U, "MaterialGpu must match std430 PbrMaterial" );
static_assert( std::is_standard_layout<MaterialGpu>::value, "MaterialGpu is an uploadable record" );
static_assert( offsetof( MaterialGpu, albedo_tex ) == 0U && offsetof( MaterialGpu, normal_tex ) == 4U && offsetof( MaterialGpu, orm_tex ) == 8U && offsetof( MaterialGpu, height_tex ) == 12U && offsetof( MaterialGpu, spec_tex ) == 16U && offsetof( MaterialGpu, roughness ) == 20U && offsetof( MaterialGpu, height_scale ) == 36U, "MaterialGpu offsets" );

inline float ggx_ndf( float no_h, float roughness )
{
    const float a = clamp_alpha( roughness );
    const float n = saturate( no_h );
    const float d = n * n * ( a - 1.0F ) + 1.0F;
    return a / ( kPi * d * d );
}
inline float ggx_lambda( float no_x, float roughness )
{
    const float n = (std::min)( 1.0F, (std::max)( no_x, kMinDenominator ) );
    const float a = clamp_alpha( roughness );
    const float t2 = (1.0F - n * n) / ( n * n );
    return 0.5F * ( -1.0F + safe_sqrt( 1.0F + a * t2 ) );
}
inline float smith_g2_correlated( float no_v, float no_l, float roughness )
{
    return 1.0F / ( 1.0F + ggx_lambda( no_v, roughness ) + ggx_lambda( no_l, roughness ) );
}
inline float smith_g1( float no_v, float roughness ) { return 1.0F / ( 1.0F + ggx_lambda( no_v, roughness ) ); }
inline Vec3 schlick_fresnel( float vo_h, const Vec3 &f0 )
{
    const float f = std::pow( 1.0F - saturate( vo_h ), 5.0F );
    return f0 + ( Vec3{ 1.0F, 1.0F, 1.0F } - f0 ) * f;
}
inline Vec3 f0_from_metalness( const Vec3 &albedo, float metallic )
{
    return Vec3{ 0.04F, 0.04F, 0.04F } * ( 1.0F - saturate( metallic ) ) + albedo * saturate( metallic );
}
inline float luminance( const Vec3 &v ) { return 0.2126F * v.x + 0.7152F * v.y + 0.0722F * v.z; }
inline float average( const Vec3 &v ) { return ( v.x + v.y + v.z ) / 3.0F; }
inline Vec3 hadamard( const Vec3 &a, const Vec3 &b ) { return { a.x * b.x, a.y * b.y, a.z * b.z }; }

inline Vec3 lambert_diffuse( const Vec3 &albedo ) { return albedo * ( 1.0F / kPi ); }
inline Vec3 burley_diffuse( const Vec3 &albedo, float no_v, float no_l, float vo_h, float roughness )
{
    const float fd90 = 0.5F + 2.0F * vo_h * vo_h * clamp_roughness( roughness );
    const float f_v = 1.0F + ( fd90 - 1.0F ) * std::pow( 1.0F - saturate( no_v ), 5.0F );
    const float f_l = 1.0F + ( fd90 - 1.0F ) * std::pow( 1.0F - saturate( no_l ), 5.0F );
    return albedo * ( f_v * f_l / kPi );
}

/* Fdez-Agüera 2019: approximate the missing multi-bounce energy using the
 * single-scatter directional albedo E_ss.  The shader uses the same fit. */
inline Vec3 energy_compensation( const Vec3 &f0, float single_scatter_energy )
{
    const float e = saturate( single_scatter_energy );
    const float missing = 1.0F - e;
    const float favg = average( f0 );
    const float multi = ( favg * missing ) / ( 1.0F - favg * missing + kMinDenominator );
    const float factor = 1.0F + multi;
    return Vec3{ factor, factor, factor };
}
inline Vec3 reflect( const Vec3 &v, const Vec3 &n ) { return n * ( 2.0F * dot( n, v ) ) - v; }

struct VndfSample
{
    Vec3 half_vector;
    float pdf;
};
inline float vndf_pdf( const Vec3 &v, const Vec3 &m, float roughness )
{
    const float no_v = saturate( v.z );
    const float no_m = saturate( m.z );
    const float vo_m = saturate( dot( v, m ) );
    if ( no_v <= kMinDenominator || no_m <= kMinDenominator || vo_m <= kMinDenominator ) return 0.0F;
    return ggx_ndf( no_m, roughness ) * smith_g1( no_v, roughness ) * vo_m / no_v;
}
inline VndfSample sample_vndf( const Vec3 &view, float roughness, float xi0, float xi1 )
{
    const float a = clamp_roughness( roughness );
    const Vec3 vh = normalize( Vec3{ a * view.x, a * view.y, (std::max)( view.z, 0.0F ) } );
    const float lensq = vh.x * vh.x + vh.y * vh.y;
    const Vec3 t1 = lensq > kMinDenominator ? Vec3{ -vh.y, vh.x, 0.0F } / std::sqrt( lensq ) : Vec3{ 1.0F, 0.0F, 0.0F };
    const Vec3 t2 = cross( vh, t1 );
    const float radius = safe_sqrt( xi0 );
    const float phi = 2.0F * kPi * xi1;
    const float disk_x = radius * std::cos( phi );
    const float disk_y = radius * std::sin( phi );
    const float blend = 0.5F * ( 1.0F + vh.z );
    const float disk_y_blended = ( 1.0F - blend ) * safe_sqrt( 1.0F - disk_x * disk_x ) + blend * disk_y;
    const float disk_z = safe_sqrt( 1.0F - disk_x * disk_x - disk_y_blended * disk_y_blended );
    const Vec3 nh = t1 * disk_x + t2 * disk_y_blended + vh * disk_z;
    const Vec3 m = normalize( Vec3{ a * nh.x, a * nh.y, (std::max)( 0.0F, nh.z ) } );
    return { m, vndf_pdf( view, m, roughness ) };
}
inline Vec3 evaluate_specular( const Vec3 &albedo, float metallic, float roughness, const Vec3 &v, const Vec3 &l, float single_energy = 1.0F )
{
    const Vec3 h = normalize( v + l );
    const float no_v = saturate( v.z );
    const float no_l = saturate( l.z );
    const float no_h = saturate( h.z );
    const float vo_h = saturate( dot( v, h ) );
    const Vec3 f0 = f0_from_metalness( albedo, metallic );
    const Vec3 f = schlick_fresnel( vo_h, f0 );
    const float g = smith_g2_correlated( no_v, no_l, roughness );
    const float d = ggx_ndf( no_h, roughness );
    const float denom = (std::max)( 4.0F * no_v * no_l, kMinDenominator );
    const Vec3 ss = f * ( d * g / denom );
    const Vec3 ec = energy_compensation( f0, single_energy );
    return hadamard( ss, ec );
}
inline Vec3 decode_bc5_normal( float red, float green )
{
    const float x = red * 2.0F - 1.0F;
    const float y = green * 2.0F - 1.0F;
    const float z = safe_sqrt( 1.0F - x * x - y * y );
    return normalize( Vec3{ x, y, z } );
}
} // namespace pbr
#else

const float PBR_PI = 3.14159265358979323846;
const float PBR_EPSILON = 1.0e-6;
const float PBR_MIN_ROUGHNESS = 0.045;

struct PbrMaterial
{
    int albedo_tex;
    int normal_tex;
    int orm_tex;
    int height_tex;
    int spec_tex;
    vec4 factors; // roughness, metallic, AO, normal strength
    vec4 extras;  // height scale, emissive strength, flags, legacy color bits
    vec3 reserved;
};

#endif
#endif
