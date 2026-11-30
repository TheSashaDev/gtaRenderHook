#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace ik_hook {
using Address = std::uintptr_t;
struct Trampoline { void* entry = nullptr; std::size_t stolen = 0; };

// Plugin-SDK's detector uses the first code dword to distinguish the two 1.0
// US executables. This plugin's absolute addresses are for the 1.0 US Hoodlum
// image only (the compact executable has a different address map).
inline bool IsSa10UsModule(HMODULE module, Address targetRva) noexcept {
    if (module == nullptr) return false;
    const auto* const base = reinterpret_cast<const std::uint8_t*>(module);
    const auto* const dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return false;
    const auto* const nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 || nt->OptionalHeader.ImageBase != 0x00400000u ||
        reinterpret_cast<Address>(module) != 0x00400000u) return false;
    if (nt->OptionalHeader.SizeOfImage < 0x1004u || targetRva > nt->OptionalHeader.SizeOfImage - 4u) return false;
    // plugin-sdk/shared/GameVersion.cpp: GAME_10US_HOODLUM.
    const auto* const marker = reinterpret_cast<const std::uint32_t*>(base + 0x1000u);
    return *marker == 0x16197BE9u;
}

inline bool Expected(const void* target, const std::uint8_t* bytes, std::size_t count) noexcept {
    if (target == nullptr || bytes == nullptr) return false;
    const auto* actual = reinterpret_cast<const std::uint8_t*>(target);
    for (std::size_t i = 0; i < count; ++i) if (actual[i] != bytes[i]) return false;
    return true;
}

// This patch is installed from DllMain/InitializeASI before this plugin enters
// the game loop. We intentionally do not suspend threads: suspension itself is
// dangerous if a target thread owns a loader/CRT/heap lock, and a fixed five-byte
// detour cannot be made generally atomic. The loader timing is therefore part of
// the supported contract; generic late LoadLibrary injection is refused by the
// integration requirements rather than patched concurrently.
inline bool InstallJump(void* target, void* replacement, const std::uint8_t* expected,
                        std::size_t expectedCount, Trampoline& out) noexcept {
    // Supported stolen sequences are the reviewed six-byte sequence and the
    // verified PreRender seven-byte cmp instruction. Every permitted length is
    // a complete instruction boundary; future hooks must decode instructions.
    if (target == nullptr || replacement == nullptr || expected == nullptr ||
        (expectedCount != 6u && expectedCount != 7u) ||
        !Expected(target, expected, expectedCount)) return false;
    const auto source = reinterpret_cast<Address>(target);
    const auto destination = reinterpret_cast<Address>(replacement);
    const auto delta = static_cast<std::int64_t>(destination) - static_cast<std::int64_t>(source + 5u);
    if (delta < (std::numeric_limits<std::int32_t>::min)() || delta > (std::numeric_limits<std::int32_t>::max)()) return false;
    void* trampoline = VirtualAlloc(nullptr, expectedCount + 5u, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!trampoline) return false;
    std::memcpy(trampoline, target, expectedCount);
    const auto back = static_cast<std::int64_t>(source + expectedCount) -
                      static_cast<std::int64_t>(reinterpret_cast<Address>(trampoline) + expectedCount + 5u);
    if (back < (std::numeric_limits<std::int32_t>::min)() || back > (std::numeric_limits<std::int32_t>::max)()) {
        VirtualFree(trampoline, 0, MEM_RELEASE); return false;
    }
    auto* const trampBytes = reinterpret_cast<std::uint8_t*>(trampoline);
    trampBytes[expectedCount] = 0xE9;
    *reinterpret_cast<std::int32_t*>(trampBytes + expectedCount + 1u) = static_cast<std::int32_t>(back);
    FlushInstructionCache(GetCurrentProcess(), trampoline, expectedCount + 5u);
    DWORD oldProtect = 0;
    if (!VirtualProtect(target, expectedCount, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        VirtualFree(trampoline, 0, MEM_RELEASE); return false;
    }
    auto* const bytes = reinterpret_cast<std::uint8_t*>(target);
    bytes[0] = 0xE9;
    *reinterpret_cast<std::int32_t*>(bytes + 1u) = static_cast<std::int32_t>(delta);
    for (std::size_t i = 5; i < expectedCount; ++i) bytes[i] = 0x90;
    FlushInstructionCache(GetCurrentProcess(), target, expectedCount);
    DWORD ignored = 0;
    VirtualProtect(target, expectedCount, oldProtect, &ignored);
    out = {trampoline, expectedCount};
    return true;
}
} // namespace ik_hook
#else
#error "hooking.hpp is only for the Win32 ASI target"
#endif
