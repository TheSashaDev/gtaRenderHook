#pragma once
#include <cstddef>
#include <cstdint>

namespace rh::taa
{
// These blocks are deliberately vec4-sized so that the C++ and std140 layouts
// remain identical without relying on a compiler's bool or enum ABI.
struct alignas(16) ResolveParams
{
    std::uint32_t historyValid;
    std::uint32_t frameIndex;
    float sharpen;
    float historyWeight;
};
static_assert( sizeof( ResolveParams ) == 16, "ResolveParams must be one std140 slot" );
static_assert( offsetof( ResolveParams, historyValid ) == 0 );
static_assert( offsetof( ResolveParams, frameIndex ) == 4 );
static_assert( offsetof( ResolveParams, sharpen ) == 8 );
static_assert( offsetof( ResolveParams, historyWeight ) == 12 );

struct alignas(16) CameraJitter
{
    float ndcX;
    float ndcY;
    float pixelX;
    float pixelY;
};
static_assert( sizeof( CameraJitter ) == 16 );
static_assert( offsetof( CameraJitter, ndcX ) == 0 );
static_assert( offsetof( CameraJitter, ndcY ) == 4 );
static_assert( offsetof( CameraJitter, pixelX ) == 8 );
static_assert( offsetof( CameraJitter, pixelY ) == 12 );

struct alignas(8) VelocitySampleStd430
{
    float x;
    float y;
};
static_assert( sizeof( VelocitySampleStd430 ) == 8 );
static_assert( alignof( VelocitySampleStd430 ) == 8 );

struct Matrix4x4ForTests
{
    float _11, _12, _13, _14;
    float _21, _22, _23, _24;
    float _31, _32, _33, _34;
    float _41, _42, _43, _44;
};
static_assert( sizeof( Matrix4x4ForTests ) == 64 );

inline float Halton( std::uint32_t sample, std::uint32_t base ) noexcept
{
    float result = 0.0f;
    float fraction = 1.0f / static_cast<float>( base );
    while ( sample != 0u )
    {
        result += static_cast<float>( sample % base ) * fraction;
        sample /= base;
        fraction /= static_cast<float>( base );
    }
    return result;
}

inline CameraJitter JitterForFrame( std::uint32_t frame,
                                    std::uint32_t width,
                                    std::uint32_t height ) noexcept
{
    const float pixelX = Halton( frame + 1u, 2u ) - 0.5f;
    const float pixelY = Halton( frame + 1u, 3u ) - 0.5f;
    return { 2.0f * pixelX / static_cast<float>( width ),
             2.0f * pixelY / static_cast<float>( height ), pixelX, pixelY };
}

// XMFLOAT4X4 and the test matrix intentionally expose the same row members.
// The caller must apply this to the current rendering projection only; previous
// matrices and velocity remain in the unjittered camera space.
template <typename Matrix>
inline void ApplyProjectionJitter( Matrix &projection, CameraJitter jitter ) noexcept
{
    projection._31 += jitter.ndcX;
    projection._32 += jitter.ndcY;
}
} // namespace rh::taa
