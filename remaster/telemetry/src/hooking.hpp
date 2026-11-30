#pragma once
#ifndef _WIN32
#error "Win32 ASI only"
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <limits>
#include <cstddef>
namespace telemetry_hook {
using Address = std::uintptr_t;
using CallTarget = void(__cdecl*)();
inline bool IsSa10UsModule(HMODULE module) noexcept {
    if (module == nullptr) return false;
    const auto* base = reinterpret_cast<const std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 || nt->OptionalHeader.ImageBase != 0x00400000u) return false;
    if (nt->OptionalHeader.SizeOfImage < 0x1004u) return false;
    return *reinterpret_cast<const std::uint32_t*>(base + 0x1000u) == 0x16197BE9u;
}
inline bool IsExecutableTarget(Address target) noexcept {
    if (target == 0U) return false;
    MEMORY_BASIC_INFORMATION memory{};
    if (VirtualQuery(reinterpret_cast<const void*>(target), &memory, sizeof(memory)) != sizeof(memory) || memory.State != MEM_COMMIT) return false;
    const DWORD executable = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if ((memory.Protect & executable) == 0U) return false;
    HMODULE owner = nullptr;
    return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(target), &owner) != FALSE && owner != nullptr;
}
inline bool InstallCallSite(void* site, void* thunk, CallTarget& stored_target) noexcept {
    if (site == nullptr || thunk == nullptr || *reinterpret_cast<const std::uint8_t*>(site) != 0xE8U) return false;
    std::int32_t current_rel = 0;
    std::memcpy(&current_rel, reinterpret_cast<const std::uint8_t*>(site) + 1U, sizeof(current_rel));
    const Address site_address = reinterpret_cast<Address>(site);
    const Address current_target = static_cast<Address>(static_cast<std::intptr_t>(site_address + 5U) + static_cast<std::intptr_t>(current_rel));
    if (!IsExecutableTarget(current_target)) return false;
    const Address thunk_address = reinterpret_cast<Address>(thunk);
    const std::int64_t replacement_rel = static_cast<std::int64_t>(thunk_address) - static_cast<std::int64_t>(site_address + 5U);
    if (replacement_rel < (std::numeric_limits<std::int32_t>::min)() || replacement_rel > (std::numeric_limits<std::int32_t>::max)()) return false;
    DWORD old_protect = 0U;
    if (!VirtualProtect(site, 5U, PAGE_EXECUTE_READWRITE, &old_protect)) return false;
    const auto replacement = static_cast<std::int32_t>(replacement_rel);
    auto* bytes = reinterpret_cast<std::uint8_t*>(site); bytes[0] = 0xE8U; std::memcpy(bytes + 1U, &replacement, sizeof(replacement));
    FlushInstructionCache(GetCurrentProcess(), site, 5U); DWORD ignored = 0U; VirtualProtect(site, 5U, old_protect, &ignored);
    stored_target = reinterpret_cast<CallTarget>(current_target);
    return true;
}
} // namespace telemetry_hook
