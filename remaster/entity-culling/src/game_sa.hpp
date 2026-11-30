#pragma once

#include <cstdint>
#include <cstddef>

#ifndef _WIN32
#error "game_sa.hpp is only for the 32-bit Win32 ASI target"
#endif

namespace game_sa {
struct Vec3 { float x; float y; float z; };
struct CColPoint { std::uint8_t bytes[0x2C]; };
struct CEntity;
using PedPreRenderFn = void(__thiscall*)(void*);
using ProcessLineOfSightFn = bool(__cdecl*)(const Vec3&, const Vec3&, CColPoint&, CEntity*&, bool, bool, bool, bool, bool, bool, bool, bool);

// These are fixed VAs in the Hoodlum 1.0 US image, never image-base-relative.
inline constexpr std::uintptr_t kPedPreRender = 0x5E8A20;
inline constexpr std::uintptr_t kGetIsOnScreen = 0x534540;
inline constexpr std::uintptr_t kGetIsBoundingBoxOnScreen = 0x5345D0;
inline constexpr std::uintptr_t kIsVisible = 0x536BC0;
inline constexpr std::uintptr_t kProcessLineOfSight = 0x56BA00;
inline constexpr std::uintptr_t kPlayerPed = 0xB6F5F0;
inline constexpr std::uintptr_t kTheCameraGlobal = 0xB6F028;
inline constexpr std::uintptr_t kCutsceneRunningGlobal = 0xB5F851;
inline constexpr std::uintptr_t kImageBase = 0x00400000;

// Public sa-engine source records the first complete instruction as
// `83 B9 30 05 00 00 32` (cmp dword ptr [ecx+0x530], 0x32).
inline constexpr bool kPedPreRenderPrologueVerified = true;
inline constexpr std::uint8_t kPedPreRenderPrologue[] = {0x83,0xB9,0x30,0x05,0x00,0x00,0x32};

struct RuntimeApi {
    PedPreRenderFn original_pre_render = nullptr;
    ProcessLineOfSightFn process_line_of_sight = nullptr;
};
} // namespace game_sa
