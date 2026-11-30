#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

#include "culling_logic.hpp"
#include "ped_adapter.hpp"
#include "game_sa.hpp"
#include "hooking.hpp"

namespace {
using entity_culling::Camera;
using entity_culling::Engine;
using entity_culling::Result;
using entity_culling::Settings;
using entity_culling::Snapshot;

struct Config {
    Settings settings{};
    bool debug_log = false;
};
Config g_config{};
Engine g_engine{};
game_sa::RuntimeApi g_api{};
ik_hook::Trampoline g_hook{};
HMODULE g_self = nullptr;
LONG g_install_state = 0;
LONG g_config_state = 0;
LONG g_disabled = 0;
LONG g_exception_logged = 0;
std::uint32_t g_frame = 0;

void Log(const char* text) noexcept {
    if (!g_config.debug_log && std::strncmp(text, "entity-culling: hook", 19) != 0 &&
        std::strncmp(text, "entity-culling: disabled", 23) != 0) return;
    OutputDebugStringA(text); OutputDebugStringA("\n");
}

bool ReadBool(const char* section, const char* key, bool fallback, const char* path) noexcept {
    char value[16]{}; GetPrivateProfileStringA(section,key,"",value,sizeof(value),path);
    if (_stricmp(value,"1")==0 || _stricmp(value,"true")==0 || _stricmp(value,"yes")==0) return true;
    if (_stricmp(value,"0")==0 || _stricmp(value,"false")==0 || _stricmp(value,"no")==0) return false;
    return fallback;
}
float ReadFloat(const char* section, const char* key, float fallback, const char* path) noexcept {
    char value[64]{}; GetPrivateProfileStringA(section,key,"",value,sizeof(value),path);
    char* end=nullptr; const float out=std::strtof(value,&end);
    return end != value && std::isfinite(out) ? out : fallback;
}
std::uint32_t ReadUint(const char* section, const char* key, std::uint32_t fallback, const char* path) noexcept {
    char value[32]{}; GetPrivateProfileStringA(section,key,"",value,sizeof(value),path);
    char* end=nullptr; const unsigned long out=std::strtoul(value,&end,10);
    return end != value && out <= 0xFFFFFFFFUL ? static_cast<std::uint32_t>(out) : fallback;
}
void EnsureConfig() noexcept {
    if (InterlockedCompareExchange(&g_config_state,1,0) != 0) return;
    char module[MAX_PATH]{}; GetModuleFileNameA(g_self,module,MAX_PATH);
    char* slash=std::strrchr(module,'\\'); if (slash) *slash='\0';
    char ini[MAX_PATH]{}; _snprintf_s(ini,sizeof(ini),_TRUNCATE,"%s\\entity-culling.ini",module);
    g_config.settings.enabled=ReadBool("culling","enable",true,ini);
    g_config.settings.occlusion_enabled=ReadBool("culling","occlusion_enable",false,ini);
    g_config.settings.minimum_radius=ReadFloat("culling","minimum_radius_m",15.0F,ini);
    g_config.settings.hidden_frames=ReadUint("culling","hidden_frames",3,ini);
    g_config.settings.ray_budget=ReadUint("culling","ray_budget_per_frame",8,ini);
    g_config.settings.max_cache_age=ReadUint("culling","max_cache_age_frames",12,ini);
    g_config.debug_log=ReadBool("culling","debug_log",false,ini);
    if (!std::isfinite(g_config.settings.minimum_radius) || g_config.settings.minimum_radius < 0.0F) g_config.settings.minimum_radius=15.0F;
    g_engine.SetSettings(g_config.settings);
}
void DisableAfterException() noexcept {
    InterlockedExchange(&g_disabled,1);
    if (InterlockedCompareExchange(&g_exception_logged,1,0)==0) Log("entity-culling: disabled after exception");
}

Camera ReadCamera() noexcept {
    Camera camera{};
    const auto* const raw = reinterpret_cast<const std::uint8_t*>(game_sa::kTheCameraGlobal);
    camera.position = entity_culling::sa10::ReadVec(raw, entity_culling::sa10::kCameraGamePosition);
    camera.frustum_known = true;
    for (std::size_t i = 0; i < camera.frustum_normals.size(); ++i) {
        camera.frustum_normals[i] = entity_culling::sa10::ReadVec(raw, entity_culling::sa10::kCameraWorldNormals + i * sizeof(entity_culling::Vec3));
        camera.frustum_offsets[i] = entity_culling::sa10::Read<float>(raw, entity_culling::sa10::kCameraPlaneOffsets + i * sizeof(float));
    }
    return camera;
}
bool BuildSnapshot(void* ped, Snapshot& out) noexcept {
    if (ped == nullptr) return false;
    const std::uint32_t playerAddress = *reinterpret_cast<const std::uint32_t*>(game_sa::kPlayerPed);
    const auto* const player = reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(playerAddress));
    const bool cutscene = *reinterpret_cast<const bool*>(game_sa::kCutsceneRunningGlobal);
    return entity_culling::sa10::BuildSnapshot({reinterpret_cast<const std::uint8_t*>(ped), player,
                                                 reinterpret_cast<const std::uint8_t*>(game_sa::kTheCameraGlobal), cutscene},
                                                ReadCamera(), out);
}

void LogCountersIfDue() noexcept {
    if (!g_config.debug_log || (g_frame % 60U) != 0U) return;
    const auto& c = g_engine.GetCounters();
    char line[256]{};
    _snprintf_s(line, sizeof(line), _TRUNCATE,
                "entity-culling: candidates=%lu frustum=%lu helper=%lu rays=%lu visible=%lu occluded=%lu unknown=%lu culled=%lu safety=%lu",
                static_cast<unsigned long>(c.candidates), static_cast<unsigned long>(c.frustum_rejects),
                static_cast<unsigned long>(c.helper_rejects), static_cast<unsigned long>(c.rays),
                static_cast<unsigned long>(c.visible), static_cast<unsigned long>(c.occluded),
                static_cast<unsigned long>(c.unknown), static_cast<unsigned long>(c.applied_culled),
                static_cast<unsigned long>(c.safety_visible));
    Log(line);
}

bool ShouldCull(void* ped) noexcept {
    EnsureConfig();
    if (InterlockedCompareExchange(&g_disabled,0,0)!=0 || ped==nullptr) return false;
    Snapshot snapshot{};
    if (!BuildSnapshot(ped,snapshot)) return false;
    const Result result=g_engine.Evaluate(snapshot,ReadCamera(),++g_frame);
    if (g_config.debug_log && result==Result::Culled) Log("entity-culling: applied ped render cull");
    LogCountersIfDue();
    return result==Result::Culled;
}

// Keep the SEH leaf free of C++ objects with destructors (MSVC C2712).
void __fastcall HookPedPreRender(void* ped, void* edx) noexcept {
    const auto original=reinterpret_cast<game_sa::PedPreRenderFn>(g_hook.entry);
    if (original==nullptr) return;
    bool cull = false;
    __try {
        cull = ShouldCull(ped);
    } __except (GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION || GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        DisableAfterException();
    }
    if (!cull) original(ped);
    (void)edx;
}

bool InstallHook(HMODULE self) noexcept {
    g_self=self;
    HMODULE exe=GetModuleHandleA(nullptr);
    constexpr std::uintptr_t hook_rva=game_sa::kPedPreRender-game_sa::kImageBase;
    if (!ik_hook::IsSa10UsModule(exe,hook_rva)) return false;
    if (!game_sa::kPedPreRenderPrologueVerified) return false;
    g_api.original_pre_render = nullptr;
    return ik_hook::InstallJump(reinterpret_cast<void*>(game_sa::kPedPreRender),
                                 reinterpret_cast<void*>(&HookPedPreRender),
                                 game_sa::kPedPreRenderPrologue,
                                 sizeof(game_sa::kPedPreRenderPrologue), g_hook);
}
void TryInstall(HMODULE self) noexcept {
    if (InterlockedCompareExchange(&g_install_state,1,0)!=0) return;
    if (InstallHook(self)) InterlockedExchange(&g_install_state,2); else InterlockedExchange(&g_install_state,0);
}
} // namespace

extern "C" __declspec(dllexport) void InitializeASI() noexcept {
    HMODULE self=nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCSTR>(&InitializeASI),&self);
    TryInstall(self);
}
extern "C" BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID) noexcept {
    if (reason==DLL_PROCESS_ATTACH) {
        // DllMain runs under the loader lock: do not parse INI, allocate a
        // trampoline, change page protections, or call game code here.
        g_self = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}
