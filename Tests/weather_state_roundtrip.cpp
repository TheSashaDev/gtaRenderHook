#include "data_desc/weather_state.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace
{
class ByteWriter
{
  public:
    explicit ByteWriter( std::uint8_t *data ) : data_( data ) {}

    template <typename T> void Write( const T &value )
    {
        static_assert( std::is_trivially_copyable_v<T> );
        std::memcpy( data_ + offset_, &value, sizeof( T ) );
        offset_ += sizeof( T );
    }

    [[nodiscard]] std::size_t Size() const { return offset_; }

  private:
    std::uint8_t *data_;
    std::size_t   offset_{};
};

class ByteReader
{
  public:
    explicit ByteReader( const std::uint8_t *data ) : data_( data ) {}

    template <typename T> const T *Read()
    {
        const auto *value = reinterpret_cast<const T *>( data_ + offset_ );
        offset_ += sizeof( T );
        return value;
    }

    template <typename T> const T *Current()
    {
        return reinterpret_cast<const T *>( data_ + offset_ );
    }

    void Skip( std::size_t count ) { offset_ += count; }

  private:
    const std::uint8_t *data_;
    std::size_t         offset_{};
};

const rh::rw::engine::WeatherState *DeserializeWeather( ByteReader &reader )
{
    const auto *weather = reader.Current<rh::rw::engine::WeatherState>();
    const bool has_block =
        ( weather->version & 0xFFFFFF00U ) ==
        rh::rw::engine::WeatherStateProtocolTag;
    if ( !has_block )
        return nullptr;
    reader.Skip( sizeof( rh::rw::engine::WeatherState ) );
    return weather->version == rh::rw::engine::WeatherStateVersion ? weather
                                                                    : nullptr;
}
} // namespace

static_assert( sizeof( rh::rw::engine::WeatherState ) == 28U );
static_assert( offsetof( rh::rw::engine::WeatherState, timeSeconds ) == 24U );

int main()
{
    using rh::rw::engine::WeatherState;

    WeatherState expected{ rh::rw::engine::WeatherStateVersion,
                           0.25f,
                           0.5f,
                           1.0f,
                           3,
                           8,
                           22,
                           47,
                           0,
                           1234.5f };
    alignas( WeatherState )
        std::array<std::uint8_t, sizeof( WeatherState ) + sizeof( std::uint32_t )>
            bytes{};
    ByteWriter writer( bytes.data() );
    writer.Write( expected );
    constexpr std::uint32_t marker = 0xA5A5A5A5U;
    writer.Write( marker );
    assert( writer.Size() == bytes.size() );

    ByteReader reader( bytes.data() );
    const auto *actual = DeserializeWeather( reader );
    assert( actual != nullptr );
    assert( std::memcmp( actual, &expected, sizeof( expected ) ) == 0 );
    assert( *reader.Read<std::uint32_t>() == marker );

    alignas( std::uint64_t )
        std::array<std::uint8_t, sizeof( std::uint64_t ) + sizeof( std::uint32_t )>
            old_bytes{};
    ByteWriter old_writer( old_bytes.data() );
    constexpr std::uint64_t old_light_count = 0U;
    old_writer.Write( old_light_count );
    old_writer.Write( marker );
    ByteReader old_reader( old_bytes.data() );
    assert( DeserializeWeather( old_reader ) == nullptr );
    assert( *old_reader.Read<std::uint64_t>() == old_light_count );
    assert( *old_reader.Read<std::uint32_t>() == marker );

    expected.version++;
    bytes.fill( 0U );
    ByteWriter mismatched_writer( bytes.data() );
    mismatched_writer.Write( expected );
    mismatched_writer.Write( marker );
    ByteReader mismatched_reader( bytes.data() );
    assert( DeserializeWeather( mismatched_reader ) == nullptr );
    assert( *mismatched_reader.Read<std::uint32_t>() == marker );
}
