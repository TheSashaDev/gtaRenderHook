#pragma once
#include "culling_logic.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace entity_culling::sa10 {
inline constexpr std::uintptr_t kPlayerPedGlobal = 0xB6F5F0;
inline constexpr std::uintptr_t kTheCameraGlobal = 0xB6F028;
inline constexpr std::uintptr_t kCutsceneRunningGlobal = 0xB5F851;
inline constexpr std::size_t kMatrixPointer = 0x14;
inline constexpr std::size_t kPlacementPosition = 0x04;
inline constexpr std::size_t kEntityRwObject = 0x18;
inline constexpr std::size_t kPedWeaponObject = 0x4F4;
inline constexpr std::size_t kPedGunflashObject = 0x4F8;
inline constexpr std::size_t kPedGogglesObject = 0x4FC;
inline constexpr std::size_t kEntityFlags = 0x1C;
inline constexpr std::size_t kEntityRandomSeed = 0x20;
inline constexpr std::size_t kEntityType = 0x36;
inline constexpr std::size_t kPedFlags = 0x46C;
inline constexpr std::size_t kPedCreatedBy = 0x484;
inline constexpr std::size_t kPedState = 0x530;
inline constexpr std::size_t kPedContactEntity = 0x584;
inline constexpr std::size_t kPedVehicle = 0x58C;
inline constexpr std::size_t kPedFire = 0x730;
inline constexpr std::size_t kPhysicalDamageIntensity = 0xD8;
inline constexpr std::size_t kPhysicalDamageEntity = 0xDC;
inline constexpr std::size_t kPedTargetObject = 0x71C;
inline constexpr std::size_t kPedLookTarget = 0x738;
inline constexpr std::size_t kPedDeathTime = 0x750;
inline constexpr std::size_t kPedLastWeaponDamage = 0x760;
inline constexpr std::size_t kPedLastEntityDamage = 0x764;
inline constexpr std::size_t kPhysicalFlags = 0x40;
inline constexpr std::size_t kMoveSpeed = 0x44;
inline constexpr std::size_t kTurnSpeed = 0x50;
inline constexpr std::size_t kForce = 0x74;
inline constexpr std::size_t kTorque = 0x80;
inline constexpr std::size_t kNumCollided = 0xB9;
inline constexpr std::size_t kAttachedTo = 0xFC;
inline constexpr std::size_t kCameraTarget = 0x958;
inline constexpr std::size_t kCameraFading = 0x51;
inline constexpr std::size_t kCameraTransition = 0x58;
inline constexpr std::size_t kCameraGamePosition = 0x908;
inline constexpr std::size_t kCameraWorldNormals = 0xB54;
inline constexpr std::size_t kCameraPlaneOffsets = 0xBB4;

#if defined(_WIN32) && !defined(_WIN64)
static_assert(sizeof(void*) == 4, "GTA SA ABI is 32-bit");
static_assert(sizeof(std::uint32_t) == sizeof(void*), "pointer fields must be read as uint32_t");
#endif

struct AdapterView {
    const std::uint8_t* memory = nullptr;
    const std::uint8_t* player = nullptr;
    const std::uint8_t* camera = nullptr;
    bool cutscene = false;
};

template <typename T> inline T Read(const std::uint8_t* p, std::size_t off) noexcept {
    T value{}; std::memcpy(&value, p + off, sizeof(T)); return value;
}
inline bool Bit(const std::uint8_t* p, std::size_t off, unsigned bit) noexcept {
    return (Read<std::uint8_t>(p, off + bit / 8U) & static_cast<std::uint8_t>(1U << (bit % 8U))) != 0U;
}
inline Vec3 ReadVec(const std::uint8_t* p, std::size_t off) noexcept { return Read<Vec3>(p, off); }
inline bool NearZero(const Vec3& v) noexcept {
    return Finite(v) && std::fabs(v.x) <= 0.001F && std::fabs(v.y) <= 0.001F && std::fabs(v.z) <= 0.001F;
}
inline bool SafePedState(std::int32_t state) noexcept {
    return state == 1 || state == 15 || state == 33 || state == 34;
}
inline bool PhysicalActive(const std::uint8_t* p) noexcept {
    const std::uint32_t flags = Read<std::uint32_t>(p, kPhysicalFlags);
    constexpr std::uint32_t unsafeFlags = (1U << 8U) | (1U << 10U) | (1U << 11U) | (1U << 12U) |
                                           (1U << 25U) | (1U << 27U);
    return (flags & unsafeFlags) != 0U || !NearZero(ReadVec(p, kMoveSpeed)) || !NearZero(ReadVec(p, kTurnSpeed)) ||
           !NearZero(ReadVec(p, kForce)) || !NearZero(ReadVec(p, kTorque)) || Read<std::uint8_t>(p, kNumCollided) != 0U ||
           Read<std::uint32_t>(p, kAttachedTo) != 0U || Read<std::uint32_t>(p, kPedContactEntity) != 0U;
}
inline bool GameplayVisible(const std::uint8_t* p) noexcept {
    // ped flags: first 32 bits, second 32 bits, third 32 bits, fourth 32 bits.
    return Bit(p, kPedFlags, 4U) || Bit(p, kPedFlags, 7U) || Bit(p, kPedFlags, 16U) ||
           Bit(p, kPedFlags, 17U) || Bit(p, kPedFlags, 61U) || Bit(p, kPedFlags, 96U) ||
           Bit(p, kPedFlags, 100U) || Bit(p, kPedFlags, 101U) || Bit(p, kPedFlags, 104U) ||
           Bit(p, kPedFlags, 105U) || Read<std::uint32_t>(p, kPedTargetObject) != 0U ||
           Read<std::uint32_t>(p, kPedLookTarget) != 0U || Read<std::uint32_t>(p, kPedFire) != 0U;
}
inline bool BuildSnapshot(const AdapterView& view, const Camera& camera, Snapshot& out) noexcept {
    if (view.memory == nullptr || view.camera == nullptr || view.cutscene) return false;
    const std::uint8_t* p = view.memory;
    if (Read<std::uint32_t>(p, kEntityRwObject) == 0U || (Read<std::uint32_t>(p, kEntityType) & 7U) != 3U) return false;
    const std::uint32_t matrix = Read<std::uint32_t>(p, kMatrixPointer);
    const Vec3 position = matrix != 0U ? ReadVec(reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(matrix)), 0x30U) : ReadVec(p, kPlacementPosition);
    if (!Finite(position) || !Finite(camera.position)) return false;
    out = {};
    out.id = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(p));
    out.generation = Read<std::uint16_t>(p, kEntityRandomSeed);
    if (out.generation == 0U) out.generation = 1U;
    out.position = position; out.radius = 2.0F; out.is_ped = true; out.in_world = true;
    out.player = p == view.player; out.player_vehicle = out.player;
    out.mission = Read<std::uint8_t>(p, kPedCreatedBy) == 2U || Read<std::uint8_t>(p, kPedCreatedBy) == 3U;
    out.occupant = Bit(p, kPedFlags, 8U) || Read<std::uint32_t>(p, kPedVehicle) != 0U;
    if (Read<std::uint32_t>(view.camera, kCameraTarget) == static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p))) out.camera_target = true;
    if (view.player != nullptr) {
        const std::uint32_t vehicle = Read<std::uint32_t>(view.player, kPedVehicle);
        if (vehicle != 0U) {
            const auto* const vehicleBytes = reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(vehicle));
            const std::uint32_t vehicleMatrix = Read<std::uint32_t>(vehicleBytes, kMatrixPointer);
            if (vehicleMatrix != 0U) {
                const Vec3 vehiclePosition = ReadVec(reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(vehicleMatrix)), 0x30U);
                const Vec3 delta = Sub(position, vehiclePosition);
                if (Finite(delta) && Dot(delta, delta) <= 225.0F) out.occupant = true;
            }
        }
    }
    const std::int32_t state = Read<std::int32_t>(p, kPedState);
    out.physics_active = PhysicalActive(p) || Read<float>(p, kPhysicalDamageIntensity) != 0.0F || Read<std::uint32_t>(p, kPhysicalDamageEntity) != 0U || Bit(p, kPedFlags, 9U) || Bit(p, kPedFlags, 10U) ||
                         Bit(p, kPedFlags, 11U) || Bit(p, kPedFlags, 36U) || Bit(p, kPedFlags, 84U) ||
                         Bit(p, kPedFlags, 91U) || Bit(p, kPedFlags, 95U) || !SafePedState(state);
    out.recently_damaged = Read<std::uint32_t>(p, kPedLastEntityDamage) != 0U ||
                           Read<std::int32_t>(p, kPedLastWeaponDamage) != -1 || Read<std::int32_t>(p, kPedDeathTime) != 0;
    out.gameplay_visible = GameplayVisible(p);
    // PreRenderAfterTest performs weapon/gunflash/goggle transforms and later
    // consumers may read these objects or HAnim bone matrices. Do not skip it.
    out.render_side_effects = Read<std::uint32_t>(p, kPedWeaponObject) != 0U ||
                              Read<std::uint32_t>(p, kPedGunflashObject) != 0U ||
                              Read<std::uint32_t>(p, kPedGogglesObject) != 0U;
    out.attached = Read<std::uint32_t>(p, kAttachedTo) != 0U;
    out.shadow_candidate = true;
    out.cutscene_actor = view.cutscene;
    out.transition = Read<std::uint8_t>(view.camera, kCameraFading) != 0U || Read<std::uint8_t>(view.camera, kCameraTransition) != 0U;
    out.engine_frustum_known = true;
    const Vec3 d = Sub(position, camera.position);
    out.engine_frustum_visible = true;
    if (camera.frustum_known) {
        for (std::size_t i = 0; i < camera.frustum_normals.size(); ++i) {
            if (Dot(d, camera.frustum_normals[i]) > camera.frustum_offsets[i] - Dot(camera.position, camera.frustum_normals[i]) + out.radius) { out.engine_frustum_visible = false; break; }
        }
    }
    return true;
}
} // namespace entity_culling::sa10
