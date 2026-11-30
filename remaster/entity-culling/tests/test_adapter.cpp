#include "ped_adapter.hpp"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>
using namespace entity_culling;
using namespace entity_culling::sa10;
template <typename T> static void Put(std::vector<std::uint8_t>& b, std::size_t off, T value) { std::memcpy(b.data()+off,&value,sizeof(value)); }
static Camera C() { Camera c{}; c.position={0,0,0}; c.frustum_known=false; return c; }
static std::vector<std::uint8_t> Ped() {
    std::vector<std::uint8_t> b(0xA00,0); const std::uint32_t rw=0x1234; Put(b,kEntityRwObject,rw);
    const std::uint32_t type=3; Put(b,kEntityType,type); const std::uint16_t seed=7; Put(b,kEntityRandomSeed,seed);
    const std::int32_t state=1; Put(b,kPedState,state); const std::int32_t damage=-1; Put(b,kPedLastWeaponDamage,damage);
    const Vec3 pos{0,20,0}; Put(b,kPlacementPosition,pos); const std::uint32_t flags=0; Put(b,kPhysicalFlags,flags);
    return b;
}
static void TestSafe() { auto b=Ped(); Snapshot s{}; assert(BuildSnapshot({b.data(),nullptr,b.data(),false},C(),s)); assert(!SafetyForcesVisible(s)); }
static void TestFields() {
    auto b=Ped(); Snapshot s{};
    auto check=[&](std::size_t off, auto value, auto predicate){ Put(b,off,value); assert(BuildSnapshot({b.data(),nullptr,b.data(),false},C(),s)); assert(predicate(s)); b=Ped(); };
    check(kPedCreatedBy,std::uint8_t{2},[](const Snapshot& x){return x.mission;});
    check(kPedVehicle,std::uint32_t{0x1000},[](const Snapshot& x){return x.occupant;});
    check(kPedState,std::int32_t{48},[](const Snapshot& x){return x.physics_active;});
    check(kPedLastEntityDamage,std::uint32_t{0x1000},[](const Snapshot& x){return x.recently_damaged;});
    check(kPedFlags,std::uint32_t{1U<<9U},[](const Snapshot& x){return x.physics_active;});
    check(kPedFlags,std::uint32_t{1U<<4U},[](const Snapshot& x){return x.gameplay_visible;});
}
static void TestFourBytePointerFields() {
    auto b = Ped();
    // Deliberately put a distinct flag word immediately after the 32-bit pointer.
    // A host 64-bit pointer read would consume/overlap this next field.
    Put(b, kEntityRwObject, std::uint32_t{0x11223344U});
    Put(b, kEntityFlags, std::uint32_t{0x55667788U});
    assert(Read<std::uint32_t>(b.data(), kEntityRwObject) == 0x11223344U);
    assert(Read<std::uint32_t>(b.data(), kEntityFlags) == 0x55667788U);
}
static void TestRenderSideEffects() {
    auto b = Ped(); Snapshot s{};
    Put(b, kPedWeaponObject, std::uint32_t{0x1000U});
    assert(BuildSnapshot({b.data(), nullptr, b.data(), false}, C(), s));
    assert(s.render_side_effects && SafetyForcesVisible(s));
}
static void TestCullingMapping() {
    auto b=Ped(); const Vec3 outside{100,100,0}; Put(b,kPlacementPosition,outside); Snapshot s{}; Camera c=C(); c.frustum_known=true; c.frustum_normals[0]={1,0,0}; c.frustum_offsets[0]=10.0F;
    assert(BuildSnapshot({b.data(),nullptr,b.data(),false},c,s));
    Engine e; assert(e.Evaluate(s,c,1)==Result::CullingCandidate); assert(e.Evaluate(s,c,2)==Result::CullingCandidate); assert(e.Evaluate(s,c,3)==Result::Culled);
}
static void TestPlayerAndCutscene() { auto b=Ped(); Snapshot s{}; assert(BuildSnapshot({b.data(),b.data(),b.data(),false},C(),s)); assert(s.player); assert(BuildSnapshot({b.data(),nullptr,b.data(),true},C(),s)==false); }
int main() { TestSafe(); TestFields(); TestFourBytePointerFields(); TestRenderSideEffects(); TestCullingMapping(); TestPlayerAndCutscene(); std::cout << "adapter offset tests passed\n"; }
