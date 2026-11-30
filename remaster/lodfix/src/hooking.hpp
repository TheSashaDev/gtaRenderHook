#pragma once

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace lodfix::hook {
using Address = std::uintptr_t;
using Function = void(__cdecl*)();

inline bool IsSa10UsHoodlum(HMODULE module) noexcept {
    if (module == nullptr) return false;
    const auto* base = reinterpret_cast<const std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 || nt->OptionalHeader.ImageBase != 0x00400000u ||
        nt->OptionalHeader.SizeOfImage < 0x1004u) return false;
    return *reinterpret_cast<const std::uint32_t*>(base + 0x1000u) == 0x16197BE9u;
}

inline bool Expected(const void* target, const std::uint8_t* bytes, std::size_t count) noexcept {
    if (target == nullptr || bytes == nullptr) return false;
    const auto* actual = reinterpret_cast<const std::uint8_t*>(target);
    for (std::size_t i = 0U; i < count; ++i) if (actual[i] != bytes[i]) return false;
    return true;
}

inline bool InstallPrologue(void* target, void* replacement, const std::uint8_t* expected,
                            std::size_t stolen, Function& trampoline_out) noexcept {
    if (target == nullptr || replacement == nullptr || expected == nullptr || stolen < 5U ||
        !Expected(target, expected, stolen)) return false;
    const Address source = reinterpret_cast<Address>(target);
    const Address destination = reinterpret_cast<Address>(replacement);
    const auto delta64 = static_cast<std::int64_t>(destination) - static_cast<std::int64_t>(source + 5U);
    if (delta64 < (std::numeric_limits<std::int32_t>::min)() || delta64 > (std::numeric_limits<std::int32_t>::max)()) return false;
    auto* trampoline = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, stolen + 5U, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (trampoline == nullptr) return false;
    std::memcpy(trampoline, target, stolen);
    const auto back64 = static_cast<std::int64_t>(source + stolen) -
                        static_cast<std::int64_t>(reinterpret_cast<Address>(trampoline) + stolen + 5U);
    if (back64 < (std::numeric_limits<std::int32_t>::min)() || back64 > (std::numeric_limits<std::int32_t>::max)()) {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }
    trampoline[stolen] = 0xE9u;
    *reinterpret_cast<std::int32_t*>(trampoline + stolen + 1U) = static_cast<std::int32_t>(back64);
    FlushInstructionCache(GetCurrentProcess(), trampoline, stolen + 5U);
    DWORD old_protect = 0U;
    if (!VirtualProtect(target, stolen, PAGE_EXECUTE_READWRITE, &old_protect)) {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }
    auto* bytes = reinterpret_cast<std::uint8_t*>(target);
    bytes[0] = 0xE9u;
    *reinterpret_cast<std::int32_t*>(bytes + 1U) = static_cast<std::int32_t>(delta64);
    for (std::size_t i = 5U; i < stolen; ++i) bytes[i] = 0x90u;
    FlushInstructionCache(GetCurrentProcess(), target, stolen);
    DWORD ignored = 0U;
    VirtualProtect(target, stolen, old_protect, &ignored);
    trampoline_out = reinterpret_cast<Function>(trampoline);
    return true;
}
} // namespace lodfix::hook
#else
#error "This header is only for the Win32 ASI target"
#endif
