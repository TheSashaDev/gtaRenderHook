#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "lodfix/lod_policy.hpp"
#include "hooking.hpp"

namespace {
constexpr std::uintptr_t kProcessLodRenderLists = 0x00553770u;
constexpr std::uintptr_t kLodListBase = 0x00C8E0E0u; // PC_Scratch (0xC8E0C8) + 0x18
constexpr std::uintptr_t kLodListEndPointer = 0x00B745D0u; // CRenderer::ms_pLodRenderList
constexpr std::size_t kMaxEntries = 0x1FE8U / 8U;
constexpr std::uint32_t kDisplayedSuperLowLod = 1u << 25U;
constexpr std::size_t kFlagsOffset = 0x1CU;
constexpr std::size_t kLodOffset = 0x30U;
constexpr std::size_t kChildrenOffset = 0x34U;
constexpr std::size_t kRenderedOffset = 0x35U;
constexpr std::uint8_t kExpectedPrologue[] = {0x51u, 0x53u, 0x55u, 0x56u, 0x57u};
using RenderEntry = lodfix::Entry;

lodfix::hook::Function g_original = nullptr;
HMODULE g_self = nullptr;
LONG g_state = 0;
FILE* g_log = nullptr;

void Log(const char* text) noexcept {
    if (g_log != nullptr) {
        std::fputs(text, g_log);
        std::fputc('\n', g_log);
        std::fflush(g_log);
    }
    OutputDebugStringA(text);
    OutputDebugStringA("\n");
}

void ReadConfig(bool& enabled, bool& fix_mode) noexcept {
    char path[MAX_PATH]{};
    GetModuleFileNameA(g_self, path, MAX_PATH);
    char* slash = std::strrchr(path, '\\');
    if (slash != nullptr) *slash = '\0';
    char ini[MAX_PATH]{};
    _snprintf_s(ini, sizeof(ini), _TRUNCATE, "%s\\lodfix.ini", path);
    enabled = GetPrivateProfileIntA("lodfix", "enable", 1, ini) != 0;
    char mode[32]{};
    GetPrivateProfileStringA("lodfix", "mode", "keep_parent", mode, sizeof(mode), ini);
    fix_mode = _stricmp(mode, "keep_parent") == 0;
    if (!fix_mode && _stricmp(mode, "vanilla") != 0) {
        enabled = false;
    }
}

bool Partial(const std::uint8_t* parent) noexcept {
    if (parent == nullptr) return false;
    const auto total = static_cast<unsigned>(parent[kChildrenOffset]);
    const auto rendered = static_cast<int>(static_cast<std::int8_t>(parent[kRenderedOffset]));
    return total > 1U && rendered > 0 && rendered < static_cast<int>(total);
}

bool ValidList(RenderEntry*& begin, RenderEntry*& end) noexcept {
    begin = reinterpret_cast<RenderEntry*>(kLodListBase);
    end = *reinterpret_cast<RenderEntry**>(kLodListEndPointer);
    const auto b = reinterpret_cast<std::uintptr_t>(begin);
    const auto e = reinterpret_cast<std::uintptr_t>(end);
    return end != nullptr && e >= b && ((e - b) % sizeof(RenderEntry)) == 0U &&
           ((e - b) / sizeof(RenderEntry)) <= kMaxEntries;
}

void PreparePartialGroups() noexcept {
    RenderEntry* begin = nullptr;
    RenderEntry* end = nullptr;
    if (!ValidList(begin, end)) return;
    // Adapter pass 1: preserve parent counts while suppressing child entries.
    for (RenderEntry* it = begin; it != end; ++it) {
        auto* const child = reinterpret_cast<std::uint8_t*>(it->entity);
        if (child == nullptr) continue;
        auto* const parent = *reinterpret_cast<std::uint8_t**>(child + kLodOffset);
        if (Partial(parent)) it->entity = nullptr;
    }
    // Adapter pass 2: parent entry now follows vanilla's fallback path.
    for (RenderEntry* it = begin; it != end; ++it) {
        auto* const entity = reinterpret_cast<std::uint8_t*>(it->entity);
        if (Partial(entity)) {
            entity[kRenderedOffset] = 0U;
            *reinterpret_cast<std::uint32_t*>(entity + kFlagsOffset) |= kDisplayedSuperLowLod;
        }
    }
}

void __cdecl ProcessLodRenderListsHook() noexcept {
    PreparePartialGroups();
    if (g_original != nullptr) g_original();
}

bool Install() noexcept {
    const HMODULE game = GetModuleHandleA(nullptr);
    if (!lodfix::hook::IsSa10UsHoodlum(game)) {
        Log("lodfix: not SA 1.0 US Hoodlum; refused");
        return false;
    }
    if (!lodfix::hook::InstallPrologue(reinterpret_cast<void*>(kProcessLodRenderLists),
                                       reinterpret_cast<void*>(&ProcessLodRenderListsHook),
                                       kExpectedPrologue, sizeof(kExpectedPrologue), g_original)) {
        Log("lodfix: ProcessLodRenderLists prologue signature mismatch; refused");
        return false;
    }
    return true;
}

void Initialize(HMODULE self) noexcept {
    if (InterlockedCompareExchange(&g_state, 1, 0) != 0) return;
    g_self = self;
    bool enabled = true;
    bool fix_mode = true;
    ReadConfig(enabled, fix_mode);
    if (!enabled || !fix_mode) {
        InterlockedExchange(&g_state, 2);
        Log("lodfix: disabled by configuration");
        return;
    }
    if (Install()) {
        InterlockedExchange(&g_state, 2);
        Log("lodfix: installed verified ProcessLodRenderLists detour");
    } else {
        InterlockedExchange(&g_state, 3);
    }
}
} // namespace

extern "C" __declspec(dllexport) void InitializeASI() noexcept {
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&InitializeASI), &self);
    Initialize(self);
}

extern "C" BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) noexcept {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        g_self = instance;
    }
    return TRUE;
}
