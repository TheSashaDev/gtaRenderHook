#pragma once
// Minimal GTA SA 1.0 US ABI declarations. This is factual adapter code only;
// no Rockstar data is embedded. All Rvas below are validated at runtime by the hook.

#include <cstddef>
#include <cstdint>

#ifndef _WIN32
#error "game_sa.hpp is for the Win32 ASI target; portable tests do not include it"
#endif

namespace game_sa {

struct Vec3 { float x, y, z; };
static_assert(sizeof(Vec3) == 0x0C, "CVector/RwV3d size");

// gta-reversed/source/game_sa/RenderWare/rw/rwplcore.h: RwMatrixTag order;
// Entity.h and Ped.cpp use GetMatrix().GetRight/Forward/Up and matrix pos.
struct RwMatrix {
    Vec3 right; std::uint32_t flags;
    Vec3 up; std::uint32_t pad1;
    Vec3 at; std::uint32_t pad2;
    Vec3 pos; std::uint32_t pad3;
};
static_assert(sizeof(RwMatrix) == 0x40, "RenderWare RwMatrix is 64 bytes");
static_assert(offsetof(RwMatrix, right) == 0x00 && offsetof(RwMatrix, up) == 0x10 &&
              offsetof(RwMatrix, at) == 0x20 && offsetof(RwMatrix, pos) == 0x30, "RwMatrix offsets");

struct RwObject;
struct RpAtomic;
struct RpClump;
struct RwFrame;
struct RtAnimInterpolator;
struct RpHAnimNodeInfo {
    std::int32_t nodeId;
    std::int32_t nodeIndex;
    std::int32_t flags;
    RwFrame* frame;
};
struct RpHAnimHierarchy {
    std::int32_t flags;
    std::int32_t numNodes;
    RwMatrix* matrixArray;
    void* matrixArrayUnaligned;
    RpHAnimNodeInfo* nodeInfo;
    RwFrame* parentFrame;
    RpHAnimHierarchy* parentHierarchy;
    std::int32_t rootParentOffset;
    RtAnimInterpolator* currentAnim;
};
static_assert(sizeof(RpHAnimNodeInfo) == 0x10 && offsetof(RpHAnimNodeInfo, nodeId) == 0x00 &&
              offsetof(RpHAnimNodeInfo, frame) == 0x0C, "RpHAnimNodeInfo layout");
static_assert(sizeof(RpHAnimHierarchy) == 0x24 && offsetof(RpHAnimHierarchy, flags) == 0x00 &&
              offsetof(RpHAnimHierarchy, numNodes) == 0x04 && offsetof(RpHAnimHierarchy, matrixArray) == 0x08 &&
              offsetof(RpHAnimHierarchy, nodeInfo) == 0x10 && offsetof(RpHAnimHierarchy, parentFrame) == 0x14,
              "RpHAnimHierarchy layout");
inline constexpr std::int32_t kHAnimLocalSpaceMatrices = 0x4000;
// gta-reversed/source/game_sa/Collision/ColPoint.h lines 31-51: surfaceB is +0x23, size 0x2C.
struct CColPoint {
    Vec3 point; float fieldC;
    Vec3 normal; float field1C;
    std::uint8_t surfaceA; std::uint8_t pieceA; std::uint8_t lightingA;
    std::uint8_t surfaceB; std::uint8_t pieceB; std::uint8_t lightingB;
    std::uint8_t pad26[2];
    float depth;
};
static_assert(sizeof(CColPoint) == 0x2C && offsetof(CColPoint, point) == 0x00 &&
              offsetof(CColPoint, normal) == 0x10 && offsetof(CColPoint, surfaceA) == 0x20 &&
              offsetof(CColPoint, surfaceB) == 0x23 && offsetof(CColPoint, depth) == 0x28,
              "CColPoint layout"); // plugin-sdk/game_sa/CColPoint.h
struct CEntity;
struct CStoredCollPoly;

// CEntity.h field order plus VALIDATE_SIZE(CEntity, 0x38): CPlaceable is
// 0x18 bytes, so these offsets are layout checks rather than guessed pointers.
struct CEntityPrefix32 {
    std::uint8_t placeable[0x18];
    void* rwObject;
    std::uint32_t flags;
    std::uint16_t randomSeed;
    std::uint16_t modelIndex;
    void* references;
    void* streamingLink;
    std::uint16_t scanCode;
    std::uint8_t iplIndex;
    std::uint8_t areaCode;
    std::uint32_t lod;
    std::uint8_t lodChildren;
    std::int8_t lodChildrenRendered;
    std::uint16_t info;
};
#if defined(_WIN32) && !defined(_WIN64)
static_assert(sizeof(void*) == 4, "SA 1.0 is Win32");
#endif
static_assert(sizeof(CEntityPrefix32) == 0x38 && offsetof(CEntityPrefix32, rwObject) == 0x18 &&
              offsetof(CEntityPrefix32, flags) == 0x1C && offsetof(CEntityPrefix32, info) == 0x36,
              "CEntity 1.0 US layout");

// gta-reversed/source/game_sa/Enums/eBoneTag.h (numeric IDs); matrix index is
// obtained through RpHAnimIDGetIndex, never by using this ID as an array index.
enum BoneTag : std::int16_t {
    BONE_ROOT = 0, BONE_PELVIS = 1,
    BONE_L_THIGH = 41, BONE_L_CALF = 42, BONE_L_FOOT = 43, BONE_L_TOE = 44,
    BONE_R_THIGH = 51, BONE_R_CALF = 52, BONE_R_FOOT = 53, BONE_R_TOE = 54,
    BONE_SPINE = 2, BONE_SPINE1 = 3, BONE_NECK = 4, BONE_HEAD = 5,
    BONE_R_CLAVICLE = 21, BONE_R_UPPER_ARM = 22, BONE_R_FOREARM = 23, BONE_R_HAND = 24,
    BONE_L_CLAVICLE = 31, BONE_L_UPPER_ARM = 32, BONE_L_FOREARM = 33, BONE_L_HAND = 34,
};

// gta-reversed/source/game_sa/Entity/Entity.cpp, UpdateRpHAnim (0x532B20).
using UpdateRpHAnimFn = void(__thiscall*)(CEntity*);
inline constexpr std::uintptr_t kUpdateRpHAnim = 0x532B20;
// gta-reversed/source/game_sa/RenderWare/rw/rphanim.cpp: wrapper shown for
// RpHAnimHierarchyGetMatrixArray (0x7C5120) and RpHAnimHierarchyUpdateMatrices (0x7C51D0).
using GetMatrixArrayFn = RwMatrix*(__cdecl*)(RpHAnimHierarchy*);
inline constexpr std::uintptr_t kGetMatrixArray = 0x7C5120;
using GetHierarchyFromSkinClumpFn = RpHAnimHierarchy*(__cdecl*)(RpClump*);
using BoneIdToIndexFn = std::int32_t(__cdecl*)(RpHAnimHierarchy*, std::int32_t);
// gta-reversed/source/game_sa/RwHelper.cpp: RH_ScopedGlobalInstall
// GetAnimHierarchyFromSkinClump at 0x734A40.
inline constexpr std::uintptr_t kGetHierarchyFromSkinClump = 0x734A40;
// gta-reversed/source/game_sa/RenderWare/rw/rphanim.cpp: RpHAnimIDGetIndex at
// 0x7C51A0 (the ID lookup is required; bone IDs are not matrix indices).
inline constexpr std::uintptr_t kBoneIdToIndex = 0x7C51A0;

// gta-reversed/source/game_sa/World.cpp, CWorld::ProcessVerticalLine (0x5674E0).
// gta-reversed/source/game_sa/World.h line 112; World.cpp hook install line 51: 0x56BA00.
using ProcessLineOfSightFn = bool(__cdecl*)(const Vec3&, const Vec3&, CColPoint&, CEntity*&,
                                                   bool, bool, bool, bool, bool, bool, bool, bool);
using ProcessVerticalLineFn = bool(__cdecl*)(const Vec3&, float, CColPoint&, CEntity*&, bool, bool, bool, bool, bool, bool, CStoredCollPoly*);
inline constexpr std::uintptr_t kProcessLineOfSight = 0x56BA00; // World.cpp ProcessLineOfSight
inline constexpr std::uintptr_t kProcessVerticalLine = 0x5674E0;

// gta-reversed/source/game_sa/Entity/Ped/Ped.cpp: IsAlive (0x5E0170),
// IsPedInControl (0x5E3960), GetBonePosition (0x5E4280). These calls avoid
// reproducing game-side state logic. bInVehicle/bIsInTheAir/bIsLanding are
// documented in Ped.h but their packed storage offset is deliberately not
// guessed here; the integrator must provide it after checking the executable.
using PedBoolFn = bool(__thiscall*)(void*);
inline constexpr std::uintptr_t kPedIsAlive = 0x5E0170;
inline constexpr std::uintptr_t kPedIsInControl = 0x5E3960;
inline constexpr std::uintptr_t kPedIsPlayer = 0x5DF8F0;
// CPed.h bit layout (bInVehicle is bit 8) plus validated CPed field layout:
// flags1 is at +0x46C in the 1.0 US object. This is only a read.
inline constexpr std::uintptr_t kPedFlags1 = 0x46C;
inline constexpr std::uintptr_t kPedHealth = 0x540; // Ped.h line 294, m_fHealth
inline constexpr std::uintptr_t kPedLastDamageEntity = 0x764; // Ped.h line 343, m_pLastEntityDamage
inline constexpr std::uintptr_t kPlaceableMatrix = 0x14; // Placeable.h lines 15-19, m_matrix after CSimpleTransform
inline constexpr std::uintptr_t kMatrixPosition = 0x30; // Matrix.h lines 73-81, CMatrix::m_pos
// Plain helper (MSVC rejects __thiscall on non-member functions, C3865).
using PedInVehicleFn = bool(*)(void*);
inline bool PedIsInVehicle(void* ped) {
    return ped != nullptr && ((*reinterpret_cast<const std::uint8_t*>(reinterpret_cast<const std::uint8_t*>(ped) + kPedFlags1 + 1u)) & 1u) != 0u;
}

// gta-reversed/source/game_sa/Timer.h: GetTimeStepInSeconds() is an inline
// conversion of ms_fTimeStep; keeping it as a data RVA would be build-specific.
inline constexpr std::uintptr_t kTimerFrameCounter = 0xB7CB4C; // Timer.h line 32, m_FrameCounter
inline constexpr std::uintptr_t kTimerTimeStep = 0xB7CB5C;
// Validated global addresses used only after the executable identity check.
inline constexpr std::uintptr_t kWeatherRain = 0xC81324;
inline constexpr std::uintptr_t kWeatherWetRoads = 0xC81308;
inline constexpr std::uintptr_t kSurfaceInfos = 0xB79538;
// Camera.cpp installs TheCamera at 0xB6F028 and GetGameCamPosition at 0x50AE50.
using GetGameCamPositionFn = Vec3*(__thiscall*)(void*);
inline constexpr std::uintptr_t kCameraGlobal = 0xB6F028;
inline constexpr std::uintptr_t kCameraGetPosition = 0x50AE50;
inline constexpr std::uintptr_t kPedAnimMovingShiftLocal = 0x4D8;
inline constexpr std::uintptr_t kPedAnimMovingShift = 0x550;
inline constexpr std::uintptr_t kPedCurrentRotation = 0x558;
inline constexpr std::uintptr_t kImageBase = 0x00400000;

struct RuntimeApi {
    GetMatrixArrayFn matrixArray = nullptr;
    GetHierarchyFromSkinClumpFn hierarchyFromClump = nullptr;
    BoneIdToIndexFn boneIdToIndex = nullptr;
    ProcessLineOfSightFn processLineOfSight = nullptr;
    ProcessVerticalLineFn processVerticalLine = nullptr;
    PedBoolFn isAlive = nullptr;
    PedBoolFn isInControl = nullptr;
    PedBoolFn isPlayer = nullptr;
    PedInVehicleFn isInVehicle = nullptr;
    GetGameCamPositionFn cameraPosition = nullptr;
};

inline bool IsPedType(std::uint8_t entityType) { return entityType == 3u; }

} // namespace game_sa
