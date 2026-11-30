#include "../../rw_rh_engine_lib/pbr/raster_identity_protocol.h"
#include <cassert>
#include <cstring>
#include <string_view>
int main()
{
    const auto original = gta_rh::protocol::MakeRasterIdentity("TXD_MAIN", "Wall_01");
    const auto bytes = gta_rh::protocol::Serialize(original);
    const auto decoded = gta_rh::protocol::Deserialize(bytes.data(), bytes.size());
    assert(decoded.has_value());
    assert(decoded->version == gta_rh::protocol::kRasterIdentityVersion);
    assert(gta_rh::protocol::Name(decoded->txd) == "txd_main");
    assert(gta_rh::protocol::Name(decoded->texture) == "wall_01");
    auto bad = bytes;
    bad[0] = 2U;
    assert(!gta_rh::protocol::Deserialize(bad.data(), bad.size()).has_value());
    assert(!gta_rh::protocol::Deserialize(bytes.data(), bytes.size() - 1U).has_value());
}
