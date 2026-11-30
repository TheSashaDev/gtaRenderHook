#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <vector>
#include "game_sa.hpp"
#include "hooking.hpp"
#include "ik_pipeline.hpp"
#include "ik_pipeline_reactions.hpp"
#include "mm_controller.hpp"
#include <samm/samm_db_io.hpp>

namespace {
using namespace game_sa;
using Vec3=mm_controller::Vec3; using Quat=mm_controller::Quat; using Pose=mm_controller::Pose;
struct ReactionConfig {
    bool lookAt = false;
    bool wallBrace = false;
    bool slopeLean = false;
    bool stairDamping = false;
    bool flinch = false;
    bool gait = false;
    float lookAtStrength = 1.0f;
    float wallBraceStrength = 1.0f;
    float slopeLeanStrength = 1.0f;
    float stairDampingStrength = 1.0f;
    float flinchStrength = 1.0f;
    float gaitStrength = 1.0f;
    unsigned wallRayBudget = 8U;
    float wallRayRateHz = 30.0f;
    float wallRayLength = 0.80f;
    float wallMaxDistance = 30.0f;
};
struct Config { bool mmEnable=true; bool ikEnable=true; bool debug=false; char database[MAX_PATH]{}; mm_controller::Settings mm{}; ik_pipeline::PipelineSettings ik{}; ReactionConfig reactions{}; };
Config g_config; RuntimeApi g_api; ik_hook::Trampoline g_hook; HMODULE g_self=nullptr; HANDLE g_mutex=nullptr; FILE* g_log=nullptr;
LONG g_installState=0; LONG g_configState=0; LONG g_runtimeState=0; LONG g_disabled=0; LONG g_exceptionLogged=0;
samm::Skeleton g_skeleton; std::vector<samm::Clip> g_clips; samm::Database g_database; mm_controller::Controller g_controller; Pose g_vanilla; ik_pipeline::StateCache g_cache;
// Reviewed separately; this is deliberately a clean, post-IK callback slot.
using ReactionCallback=void(*)(CEntity*, ik_pipeline::Mat34*, std::int32_t, const ik_pipeline::Result*) noexcept;
ReactionCallback g_reactions=nullptr;
struct ReactionSlot {
    void* key=nullptr; void* identity=nullptr; ik_pipeline::ReactionState state{};
    ik_pipeline::HealthFlinchState health{}; float lastSeen=-1.0e30f;
};
std::array<ReactionSlot,256> g_reactionSlots{};
ik_pipeline::ReactionRayBudget g_wallBudget{};
bool AnyReactionEnabled() noexcept;
void RunReactions(CEntity*, ik_pipeline::Mat34*, std::int32_t, const ik_pipeline::Result*) noexcept;

void Log(const char* text) noexcept { if (!g_config.debug && std::strncmp(text,"anim: hook",10)!=0 && std::strncmp(text,"anim: ABI",9)!=0 && std::strncmp(text,"anim: database",15)!=0) return; if(g_log){std::fprintf(g_log,"%s\n",text);std::fflush(g_log);} OutputDebugStringA(text); OutputDebugStringA("\n"); }
float ReadFloat(const char* sec,const char* key,float fallback,const char* path) noexcept { char b[64]{}; GetPrivateProfileStringA(sec,key,"",b,sizeof(b),path); if(!b[0]) return fallback; char* e=nullptr; const float v=std::strtof(b,&e); return e!=b&&std::isfinite(v)?v:fallback; }
unsigned ReadUnsigned(const char* sec,const char* key,unsigned fallback,const char* path) noexcept { char b[32]{}; GetPrivateProfileStringA(sec,key,"",b,sizeof(b),path); char* e=nullptr; const unsigned long v=std::strtoul(b,&e,10); return e!=b&&v>0UL&&v<=1000UL?static_cast<unsigned>(v):fallback; }
bool ReadBool(const char* sec,const char* key,bool fallback,const char* path) noexcept { char b[16]{}; GetPrivateProfileStringA(sec,key,"",b,sizeof(b),path); if(_stricmp(b,"1")==0||_stricmp(b,"true")==0||_stricmp(b,"yes")==0)return true; if(_stricmp(b,"0")==0||_stricmp(b,"false")==0||_stricmp(b,"no")==0)return false; return fallback; }
void LoadConfig() noexcept { char mod[MAX_PATH]{}; GetModuleFileNameA(g_self,mod,MAX_PATH); if(char* s=std::strrchr(mod,'\\'))*s='\0'; char ini[MAX_PATH]{}; _snprintf_s(ini,sizeof(ini),_TRUNCATE,"%s\\remaster_anim.ini",mod); char ikIni[MAX_PATH]{}; _snprintf_s(ikIni,sizeof(ikIni),_TRUNCATE,"%s\\remaster_ik.ini",mod); const char* ikPath=GetFileAttributesA(ikIni)!=INVALID_FILE_ATTRIBUTES?ikIni:ini; g_config.mmEnable=ReadBool("mm","enable",true,ini); g_config.ikEnable=ReadBool("ik","enable",true,ikPath); g_config.debug=ReadBool("anim","debug_log",false,ini); char db[MAX_PATH]{}; GetPrivateProfileStringA("mm","database","remaster_mm.smmdb",db,sizeof(db),ini); if(db[0]=='\\'||(std::strlen(db)>1U&&db[1]==':'))strncpy_s(g_config.database,db,_TRUNCATE); else _snprintf_s(g_config.database,sizeof(g_config.database),_TRUNCATE,"%s\\%s",mod,db); g_config.mm.searchPeriod=static_cast<std::size_t>(ReadUnsigned("mm","search_period",6U,ini)); g_config.mm.inertializerHalflife=ReadFloat("mm","inertializer_halflife",0.12f,ini); g_config.mm.trajectoryHalflife=ReadFloat("mm","trajectory_halflife",0.18f,ini);
 g_config.reactions.lookAt=ReadBool("reactions","look_at_enable",false,ini);
 g_config.reactions.wallBrace=ReadBool("reactions","wall_brace_enable",false,ini);
 g_config.reactions.slopeLean=ReadBool("reactions","slope_lean_enable",false,ini);
 g_config.reactions.stairDamping=ReadBool("reactions","stair_pelvis_enable",false,ini);
 g_config.reactions.flinch=ReadBool("reactions","flinch_enable",false,ini);
 g_config.reactions.gait=ReadBool("reactions","weather_gait_enable",false,ini);
 g_config.reactions.lookAtStrength=ReadFloat("reactions","look_at_strength",1.0f,ini);
 g_config.reactions.wallBraceStrength=ReadFloat("reactions","wall_brace_strength",1.0f,ini);
 g_config.reactions.slopeLeanStrength=ReadFloat("reactions","slope_lean_strength",1.0f,ini);
 g_config.reactions.stairDampingStrength=ReadFloat("reactions","stair_pelvis_strength",1.0f,ini);
 g_config.reactions.flinchStrength=ReadFloat("reactions","flinch_strength",1.0f,ini);
 g_config.reactions.gaitStrength=ReadFloat("reactions","weather_gait_strength",1.0f,ini);
 g_config.reactions.wallRayBudget=ReadUnsigned("reactions","wall_ray_budget",8U,ini);
 g_config.reactions.wallRayRateHz=ReadFloat("reactions","wall_ray_rate_hz",30.0f,ini);
 g_config.reactions.wallRayLength=ReadFloat("reactions","wall_ray_length",0.80f,ini);
 g_config.reactions.wallMaxDistance=ReadFloat("reactions","wall_max_distance",30.0f,ini);
 g_config.ik.maxDistance=ReadFloat("ik","max_distance",65.0f,ini); g_config.ik.rayRateHz=ReadFloat("ik","ray_rate_hz",30.0f,ini); g_config.ik.rayStart=ReadFloat("ik","ray_start",0.45f,ini); g_config.ik.rayLength=ReadFloat("ik","ray_length",1.50f,ini); g_config.ik.foot.maxStepUp=ReadFloat("ik","max_step_up",0.45f,ini); g_config.ik.foot.maxStepDown=ReadFloat("ik","max_step_down",0.45f,ini); g_config.ik.foot.maxPelvisDrop=ReadFloat("ik","max_pelvis_drop",0.40f,ini); g_config.ik.foot.maxPelvisRaise=ReadFloat("ik","max_pelvis_raise",0.05f,ini); g_config.ik.foot.maxFootTilt=ReadFloat("ik","max_foot_tilt_deg",35.0f,ini)*(saik::kPi/180.0f); g_config.ik.foot.ankleHeight=ReadFloat("ik","ankle_height",0.09f,ini); g_config.ik.foot.footHalflife=ReadFloat("ik","foot_halflife",0.05f,ini); g_config.ik.foot.pelvisHalflife=ReadFloat("ik","pelvis_halflife",0.08f,ini); g_config.ik.foot.tiltHalflife=ReadFloat("ik","tilt_halflife",0.06f,ini); g_cache.SetSettings(g_config.ik); g_reactions=AnyReactionEnabled()?&RunReactions:nullptr; }
void EnsureConfig() noexcept { if(InterlockedCompareExchange(&g_configState,1,0)==0)LoadConfig(); }
void DisableAfterException() noexcept { InterlockedExchange(&g_disabled,1); if(InterlockedCompareExchange(&g_exceptionLogged,1,0)==0)Log("anim: disabled after exception"); }
Vec3 ToVec(const game_sa::Vec3& v) noexcept{return{v.x,v.y,v.z};} game_sa::Vec3 ToGame(const Vec3& v) noexcept{return{v.x,v.y,v.z};}
ik_pipeline::Mat34 ToMat(const RwMatrix& m) noexcept{return{ToVec(m.right),ToVec(m.up),ToVec(m.at),ToVec(m.pos)};} void FromMat(RwMatrix& m,const ik_pipeline::Mat34& x) noexcept{m.right=ToGame(x.right);m.up=ToGame(x.up);m.at=ToGame(x.at);m.pos=ToGame(x.pos);}
Quat MatrixRotation(const ik_pipeline::Mat34& m) noexcept{return saik::FromColumns(m.right,m.up,m.at);}

bool LoadDatabase() noexcept { try { saanim::Reader reader(g_config.database); reader.Load(g_skeleton,g_clips); std::size_t lf=g_skeleton.Size(),rf=lf,hip=lf; for(std::size_t i=0;i<g_skeleton.Size();++i){if(g_skeleton.saBoneIds[i]==BONE_L_FOOT)lf=i;if(g_skeleton.saBoneIds[i]==BONE_R_FOOT)rf=i;if(g_skeleton.saBoneIds[i]==BONE_PELVIS)hip=i;} if(!g_skeleton.Valid()||g_skeleton.Size()>64U||g_clips.empty()||lf>=g_skeleton.Size()||rf>=g_skeleton.Size()||hip>=g_skeleton.Size())throw std::runtime_error("invalid skeleton roles"); if(!g_database.BuildFromClips(g_clips,g_skeleton,{lf,rf,hip}))throw std::runtime_error("index build failed"); if(!g_controller.Configure(g_skeleton,g_database,g_config.mm))throw std::runtime_error("controller setup failed"); g_vanilla.localRotations.assign(g_skeleton.Size(),Quat::Identity());g_vanilla.localTranslations.assign(g_skeleton.Size(),Vec3{}); Log("anim: database loaded"); return true; } catch(const std::exception&) { Log("anim: database missing or invalid; pure IK mode"); return false; } }
void EnsureRuntime() noexcept { EnsureConfig(); if(InterlockedCompareExchange(&g_runtimeState,0,0)!=0)return; if(InterlockedCompareExchange(&g_runtimeState,1,0)==0)InterlockedExchange(&g_runtimeState,LoadDatabase()?2:3); }

bool BuildVanillaPose(const RpHAnimHierarchy& h,const RwMatrix* matrices,std::array<std::int32_t,64>& ids) noexcept { if(h.numNodes<=0||h.numNodes>64||matrices==nullptr||h.nodeInfo==nullptr||g_skeleton.Size()==0U||g_skeleton.Size()>64U)return false; ids.fill(-1); for(std::size_t b=0;b<g_skeleton.Size();++b){const std::int32_t index=g_api.boneIdToIndex?g_api.boneIdToIndex(const_cast<RpHAnimHierarchy*>(&h),g_skeleton.saBoneIds[b]):-1; if(index<0||index>=h.numNodes)return false; ids[b]=index;} std::array<ik_pipeline::Mat34,64> world{};std::array<Quat,64> wr{}; for(std::int32_t i=0;i<h.numNodes;++i)world[static_cast<std::size_t>(i)]=ToMat(matrices[i]); for(std::size_t b=0;b<g_skeleton.Size();++b){const std::size_t i=static_cast<std::size_t>(ids[b]);const int p=g_skeleton.parents[b]; if(p<0){wr[b]=MatrixRotation(world[i]);g_vanilla.localRotations[b]=saik::Normalize(wr[b]);g_vanilla.localTranslations[b]=Vec3{};}else{const std::size_t pi=static_cast<std::size_t>(p);const Quat inv=saik::Conjugate(wr[pi]);wr[b]=MatrixRotation(world[i]);g_vanilla.localRotations[b]=saik::Normalize(inv*wr[b]);g_vanilla.localTranslations[b]=saik::Rotate(inv,world[i].pos-world[static_cast<std::size_t>(ids[pi])].pos);}} g_vanilla.rootTranslation=Vec3{};g_vanilla.rootRotation=Quat::Identity();return mm_controller::Finite(g_vanilla); }
void ApplyPose(std::array<ik_pipeline::Mat34,64>& world, const RpHAnimHierarchy& h,
                const std::array<std::int32_t,64>& ids, const Pose& pose) noexcept {
    std::array<Quat,64> wr{};
    for (std::size_t b=0;b<g_skeleton.Size();++b) {
        const std::size_t i=static_cast<std::size_t>(ids[b]);
        const int p=g_skeleton.parents[b];
        const Quat local=b<pose.localRotations.size()?samm::FiniteOr(pose.localRotations[b]):Quat::Identity();
        const Vec3 tr=b<pose.localTranslations.size()?samm::FiniteOr(pose.localTranslations[b]):Vec3{};
        if (p<0) wr[b]=MatrixRotation(world[i]);
        else { const std::size_t pi=static_cast<std::size_t>(p); wr[b]=saik::Normalize(wr[pi]*local); world[i].pos=world[static_cast<std::size_t>(ids[pi])].pos+saik::Rotate(wr[pi],tr); }
        saik::ToColumns(wr[b],world[i].right,world[i].up,world[i].at);
    }
    (void)h;
}

bool Hit(const Vec3& foot,const Vec3& up,ik_pipeline::GroundHit& out) noexcept { if(!g_api.processVerticalLine)return false; CColPoint cp{};CEntity* hitEntity=nullptr;const Vec3 origin=foot+up*g_config.ik.rayStart;const float endpoint=origin.z-g_config.ik.rayLength;const bool ok=g_api.processVerticalLine(ToGame(origin),endpoint,cp,hitEntity,true,true,true,true,false,false,nullptr);const Vec3 p=ToVec(cp.point),n=ToVec(cp.normal);if(!ok||!saik::IsFinite(p)||!saik::IsFinite(n))return false;out={true,p,n,cp.surfaceB};return true;}
bool WallHit(const ik_pipeline::Ray& ray, ik_pipeline::GroundHit& out) noexcept {
    if (!g_api.processLineOfSight || !ray.enabled || !std::isfinite(ray.length)) return false;
    CColPoint cp{}; CEntity* hitEntity=nullptr;
    const Vec3 target=ray.origin+ray.direction*ray.length;
    const bool ok=g_api.processLineOfSight(ToGame(ray.origin),ToGame(target),cp,hitEntity,
                                           true,false,false,true,false,false,false,false);
    const Vec3 p=ToVec(cp.point),n=ToVec(cp.normal);
    if(!ok||!saik::IsFinite(p)||!saik::IsFinite(n)) return false;
    out={true,p,n,cp.surfaceB}; return true;
}
bool Eligible(CEntity* entity,void*& rwObject) noexcept { if(!entity)return false; auto* bytes=reinterpret_cast<std::uint8_t*>(entity); const std::uint32_t flags=*reinterpret_cast<const std::uint32_t*>(bytes+0x1C);const std::uint8_t type=static_cast<std::uint8_t>(bytes[0x36]&7U);if(!IsPedType(type)||(flags&(1U<<23))!=0U)return false;void* ped=entity;if(!g_api.isAlive(ped)||!g_api.isInControl(ped)||g_api.isInVehicle(ped))return false;rwObject=*reinterpret_cast<void**>(bytes+0x18);return rwObject!=nullptr;}
ik_pipeline::Result RunIK(CEntity* entity, RpHAnimHierarchy& h, std::array<ik_pipeline::Mat34,64>& mats) {
    ik_pipeline::Result result;
    if (!g_config.ikEnable || h.numNodes <= 0 || h.numNodes > 64 ||
        (h.flags & kHAnimLocalSpaceMatrices) != 0 || !g_api.boneIdToIndex) return result;
    std::array<std::int32_t,9> id{};
    const std::array<std::int32_t,9> tags = {BONE_ROOT,BONE_L_THIGH,BONE_L_CALF,BONE_L_FOOT,BONE_L_TOE,
                                              BONE_R_THIGH,BONE_R_CALF,BONE_R_FOOT,BONE_R_TOE};
    for (std::size_t i=0; i<tags.size(); ++i) {
        id[i] = g_api.boneIdToIndex(&h,tags[i]);
        if (id[i] < 0 || id[i] >= h.numNodes) return result;
    }
    std::array<ik_pipeline::Mat34*,64> other{};
    std::size_t count=0;
    for (std::int32_t i=0; i<h.numNodes; ++i) {
        if (i != id[0] && count < other.size()) other[count++] = &mats[static_cast<std::size_t>(i)];
    }
    ik_pipeline::Skeleton sk{&mats[static_cast<std::size_t>(id[0])],&mats[static_cast<std::size_t>(id[1])],
        &mats[static_cast<std::size_t>(id[2])],&mats[static_cast<std::size_t>(id[3])],
        &mats[static_cast<std::size_t>(id[4])],&mats[static_cast<std::size_t>(id[5])],
        &mats[static_cast<std::size_t>(id[6])],&mats[static_cast<std::size_t>(id[7])],
        &mats[static_cast<std::size_t>(id[8])],other.data(),count};
    const float now=static_cast<float>(GetTickCount64())*0.001f;
    float distance=0.0f;
    if (g_api.cameraPosition) {
        game_sa::Vec3* camera=g_api.cameraPosition(reinterpret_cast<void*>(kCameraGlobal));
        if (camera && saik::IsFinite(ToVec(*camera))) distance=saik::Length(mats[static_cast<std::size_t>(id[0])].pos-ToVec(*camera));
    }
    g_cache.Cleanup(now);
    const auto plan=g_cache.Plan(entity,mats[static_cast<std::size_t>(id[3])],mats[static_cast<std::size_t>(id[7])],
                                 Vec3{0,0,1},distance,now,*reinterpret_cast<void**>(reinterpret_cast<std::uint8_t*>(entity)+0x18));
    if (plan.culled) return result;
    ik_pipeline::GroundHit left{},right{};
    if (plan.shouldTrace) {
        Hit(mats[static_cast<std::size_t>(id[3])].pos,{0,0,1},left);
        Hit(mats[static_cast<std::size_t>(id[7])].pos,{0,0,1},right);
        g_cache.StoreHits(entity,left,right,now);
    } else if (!g_cache.CachedHits(entity,left,right)) return result;
    const float raw=*reinterpret_cast<const float*>(kTimerTimeStep);
    ik_pipeline::PedState state{};
    state.key=entity; state.now=now; state.dt=std::isfinite(raw)&&raw>0.0f?raw/50.0f:1.0f/60.0f;
    state.distance=distance;
    state.animGroundHeight=(std::min)(mats[static_cast<std::size_t>(id[3])].pos.z,mats[static_cast<std::size_t>(id[7])].pos.z)-g_config.ik.foot.ankleHeight;
    const float heading=*reinterpret_cast<const float*>(reinterpret_cast<const std::uint8_t*>(entity)+kPedCurrentRotation);
    state.forward=std::isfinite(heading)?Vec3{std::sin(heading),std::cos(heading),0}:Vec3{0,1,0};
    return ik_pipeline::Apply(sk,left,right,state,g_cache);
}

ReactionSlot* FindReactionSlot(void* key, void* identity, float now) noexcept {
    if (key == nullptr) return nullptr;
    ReactionSlot* freeSlot=nullptr;
    ReactionSlot* oldest=&g_reactionSlots[0];
    for (ReactionSlot& slot : g_reactionSlots) {
        if (slot.key == key) {
            if (identity != nullptr && slot.identity != nullptr && slot.identity != identity) {
                slot=ReactionSlot{}; slot.key=key; slot.identity=identity;
            }
            if (identity != nullptr) slot.identity=identity;
            slot.lastSeen=now;
            return &slot;
        }
        if (slot.key == nullptr && freeSlot == nullptr) freeSlot=&slot;
        if (slot.lastSeen < oldest->lastSeen) oldest=&slot;
    }
    ReactionSlot* selected=freeSlot != nullptr ? freeSlot : oldest;
    *selected=ReactionSlot{}; selected->key=key; selected->identity=identity; selected->lastSeen=now;
    return selected;
}

bool AnyReactionEnabled() noexcept {
    return g_config.reactions.lookAt || g_config.reactions.wallBrace || g_config.reactions.slopeLean ||
           g_config.reactions.stairDamping || g_config.reactions.flinch || g_config.reactions.gait;
}

bool ReactionBone(RpHAnimHierarchy& hierarchy, ik_pipeline::Mat34* mats, std::int32_t count,
                  std::int32_t tag, ik_pipeline::Mat34*& out) noexcept {
    out=nullptr;
    if (!g_api.boneIdToIndex) return false;
    const std::int32_t index=g_api.boneIdToIndex(&hierarchy,tag);
    if (index < 0 || index >= count) return false;
    out=&mats[static_cast<std::size_t>(index)];
    return true;
}

void RunReactions(CEntity* entity, ik_pipeline::Mat34* mats, std::int32_t count,
                  const ik_pipeline::Result* footResult) noexcept {
    if (!AnyReactionEnabled() || entity == nullptr || mats == nullptr || count <= 0 || count > 64 || !g_api.boneIdToIndex) return;
    RpClump* clump=nullptr;
    void* rw=nullptr;
    std::uint8_t* bytes=reinterpret_cast<std::uint8_t*>(entity);
    rw=*reinterpret_cast<void**>(bytes+0x18);
    clump=reinterpret_cast<RpClump*>(rw);
    RpHAnimHierarchy* hierarchy=g_api.hierarchyFromClump ? g_api.hierarchyFromClump(clump) : nullptr;
    if (!hierarchy) return;
    const std::uint64_t frameStamp=static_cast<std::uint64_t>(*reinterpret_cast<const std::uint32_t*>(kTimerFrameCounter));
    const float now=static_cast<float>(GetTickCount64())*0.001f;
    ReactionSlot* slot=FindReactionSlot(entity,rw,now);
    if (!slot) return;
    ik_pipeline::ReactionBones bones{};
    ReactionBone(*hierarchy,mats,count,BONE_SPINE1,bones.spine1);
    ReactionBone(*hierarchy,mats,count,BONE_NECK,bones.neck);
    ReactionBone(*hierarchy,mats,count,BONE_HEAD,bones.head);
    ReactionBone(*hierarchy,mats,count,BONE_PELVIS,bones.pelvis);
    ReactionBone(*hierarchy,mats,count,BONE_L_UPPER_ARM,bones.leftShoulder);
    ReactionBone(*hierarchy,mats,count,BONE_L_FOREARM,bones.leftElbow);
    ReactionBone(*hierarchy,mats,count,BONE_L_HAND,bones.leftHand);
    ReactionBone(*hierarchy,mats,count,BONE_R_UPPER_ARM,bones.rightShoulder);
    ReactionBone(*hierarchy,mats,count,BONE_R_FOREARM,bones.rightElbow);
    ReactionBone(*hierarchy,mats,count,BONE_R_HAND,bones.rightHand);
    const float heading=*reinterpret_cast<const float*>(bytes+kPedCurrentRotation);
    const float sx=*reinterpret_cast<const float*>(bytes+kPedAnimMovingShift);
    const float sy=*reinterpret_cast<const float*>(bytes+kPedAnimMovingShift+4U);
    const float safeHeading=std::isfinite(heading)?heading:0.0f;
    ik_pipeline::ReactionInput input{};
    input.up={0,0,1}; input.forward={std::sin(safeHeading),std::cos(safeHeading),0};
    input.velocity={(std::isfinite(sx)?sx:0.0f),(std::isfinite(sy)?sy:0.0f),0};
    const float raw=*reinterpret_cast<const float*>(kTimerTimeStep);
    input.dt=std::isfinite(raw)&&raw>0.0f?raw/50.0f:1.0f/60.0f;
    Vec3 cameraPosition{}; bool haveCamera=false;
    if (g_api.cameraPosition) { game_sa::Vec3* camera=g_api.cameraPosition(reinterpret_cast<void*>(kCameraGlobal)); if(camera) { cameraPosition=ToVec(*camera); haveCamera=saik::IsFinite(cameraPosition); input.target=cameraPosition; input.targetValid=haveCamera; } }
    const float health=*reinterpret_cast<const float*>(bytes+kPedHealth);
    void* damageEntity=*reinterpret_cast<void**>(bytes+kPedLastDamageEntity);
    Vec3 damageDirection{};
    if (damageEntity && bones.pelvis != nullptr) {
        const std::uint8_t* damageBytes=reinterpret_cast<const std::uint8_t*>(damageEntity);
        void* damageMatrix=*reinterpret_cast<void* const*>(damageBytes+kPlaceableMatrix);
        if (damageMatrix) {
            const game_sa::Vec3 damagePosition=*reinterpret_cast<const game_sa::Vec3*>(reinterpret_cast<const std::uint8_t*>(damageMatrix)+kMatrixPosition);
            const Vec3 delta=bones.pelvis->pos-ToVec(damagePosition);
            damageDirection=saik::NormalizeOr(delta,Vec3{});
        }
    }
    const auto healthPoll=ik_pipeline::PollHealthFlinch(slot->health,entity,rw,health,now,0.01f,0.10f,damageDirection,damageEntity);
    input.flinchEvent=healthPoll.triggered; input.flinch=healthPoll.event;
    ik_pipeline::GroundHit left{},right{};
    if (g_config.reactions.wallBrace && bones.leftHand != nullptr && bones.rightHand != nullptr && haveCamera && bones.pelvis != nullptr) {
        const float cameraDistance=saik::Length(bones.pelvis->pos-cameraPosition);
        g_wallBudget.Begin(frameStamp,g_config.reactions.wallRayBudget);
        const auto wallPlan = ik_pipeline::PlanReactionWallRays(*bones.leftHand, *bones.rightHand, input.up,
                                                                 saik::Cross(input.up, input.forward), now,
                                                                 slot->state.wallRays,g_config.reactions.wallRayRateHz,
                                                                 g_config.reactions.wallRayLength);
        const float wallDistanceLimit=std::isfinite(g_config.reactions.wallMaxDistance) ? (std::min)(g_config.reactions.wallMaxDistance,30.0f) : 30.0f;
        if (std::isfinite(cameraDistance) && cameraDistance <= wallDistanceLimit && wallPlan.shouldTrace) {
            saik::WallHit leftWall{},rightWall{};
            if (g_wallBudget.Reserve()) { ik_pipeline::GroundHit hit{}; if (WallHit(wallPlan.left,hit)) leftWall={hit.hit,hit.point,hit.normal}; }
            if (g_wallBudget.Reserve()) { ik_pipeline::GroundHit hit{}; if (WallHit(wallPlan.right,hit)) rightWall={hit.hit,hit.point,hit.normal}; }
            ik_pipeline::StoreReactionWallHits(slot->state.wallRays,leftWall,rightWall);
        }
    }
    if (g_cache.CachedHits(entity,left,right)) {
        input.leftWall={false,left.point,left.normal}; input.rightWall={false,right.point,right.normal};
        input.slopeNormal=saik::NormalizeOr(left.hit&&right.hit ? left.normal+right.normal : (left.hit?left.normal:right.normal), input.up);
        input.weather.leftSurface=left.surfaceB; input.weather.rightSurface=right.surfaceB;
    }
    saik::WallHit leftWall{}, rightWall{};
    if (ik_pipeline::CachedReactionWallHits(slot->state.wallRays, leftWall, rightWall)) {
        input.leftWall = leftWall; input.rightWall = rightWall;
    }
    input.weather.rain=saik::Saturate(*reinterpret_cast<const float*>(kWeatherRain));
    input.weather.wetRoads=saik::Saturate(*reinterpret_cast<const float*>(kWeatherWetRoads));
    input.footPlacementValid=footResult != nullptr && footResult->applied;
    if (input.footPlacementValid) input.footPlacement=footResult->placement;
    input.options.lookAt=g_config.reactions.lookAt; input.options.wallBrace=g_config.reactions.wallBrace;
    input.options.slopeLean=g_config.reactions.slopeLean; input.options.stairDamping=g_config.reactions.stairDamping;
    input.options.flinch=g_config.reactions.flinch; input.options.gait=g_config.reactions.gait;
    input.options.lookAtStrength=g_config.reactions.lookAtStrength; input.options.wallBraceStrength=g_config.reactions.wallBraceStrength;
    input.options.slopeLeanStrength=g_config.reactions.slopeLeanStrength; input.options.stairDampingStrength=g_config.reactions.stairDampingStrength;
    input.options.flinchStrength=g_config.reactions.flinchStrength; input.options.gaitStrength=g_config.reactions.gaitStrength;
    (void)ik_pipeline::ApplyReactions(bones,slot->state,input);
}

saik::GaitParameters CachedGait(CEntity* entity) noexcept {
    saik::WeatherSurfaceInput weather{};
    ik_pipeline::GroundHit left{},right{};
    if (g_cache.CachedHits(entity,left,right)) {
        weather.leftSurface=left.surfaceB; weather.rightSurface=right.surfaceB;
    }
    weather.rain=saik::Saturate(*reinterpret_cast<const float*>(kWeatherRain));
    weather.wetRoads=saik::Saturate(*reinterpret_cast<const float*>(kWeatherWetRoads));
    return saik::MapWeatherSurface(weather);
}

void RunUnified(CEntity* entity) {
    EnsureRuntime(); void* rw=nullptr; if(!Eligible(entity,rw))return;
    RpHAnimHierarchy* h=g_api.hierarchyFromClump(reinterpret_cast<RpClump*>(rw)); if(!h||!g_api.matrixArray)return;
    RwMatrix* matrices=g_api.matrixArray(h); if(!matrices)return;
    std::array<ik_pipeline::Mat34,64> work{};
    for(std::int32_t i=0;i<h->numNodes;++i)work[static_cast<std::size_t>(i)]=ToMat(matrices[i]);
    std::array<std::int32_t,64> ids{};
    if(g_runtimeState==2&&g_config.mmEnable&&g_api.isPlayer&&g_api.isPlayer(entity)&&BuildVanillaPose(*h,matrices,ids)) {
        const float heading=*reinterpret_cast<const float*>(reinterpret_cast<std::uint8_t*>(entity)+kPedCurrentRotation);
        const float sx=*reinterpret_cast<const float*>(reinterpret_cast<std::uint8_t*>(entity)+kPedAnimMovingShift);
        const float sy=*reinterpret_cast<const float*>(reinterpret_cast<std::uint8_t*>(entity)+kPedAnimMovingShift+4U);
        const float safe=std::isfinite(heading)?heading:0.0f; const Vec3 forward{std::sin(safe),std::cos(safe),0}; const Vec3 right{std::cos(safe),-std::sin(safe),0};
        mm_controller::TickInput input{}; input.vanillaPose=&g_vanilla; input.desiredVelocity=(std::isfinite(sx)&&std::isfinite(sy))?right*sx+forward*sy:Vec3{}; input.desiredFacing=forward;
        const saik::GaitParameters gait=g_config.reactions.gait?CachedGait(entity):saik::GaitParameters{};
        if (g_config.reactions.gait) {
            const float amount=saik::Saturate(g_config.reactions.gaitStrength);
            input.gaitEnabled=true;
            input.gaitVelocityScale=1.0f+(gait.strideScale-1.0f)*amount;
            input.gaitTrajectoryHalflifeBias=gait.caution*amount*0.08f;
        }
        std::size_t root=0,left=0,rightBone=0; for(std::size_t b=0;b<g_skeleton.Size();++b){if(g_skeleton.parents[b]<0)root=b;if(g_skeleton.saBoneIds[b]==BONE_L_FOOT)left=b;if(g_skeleton.saBoneIds[b]==BONE_R_FOOT)rightBone=b;}
        const auto rm=ToMat(matrices[static_cast<std::size_t>(ids[root])]); const Quat inv=saik::Conjugate(MatrixRotation(rm)); const Vec3 rp=rm.pos; auto cp=[&](std::size_t b){const Vec3 p=ToMat(matrices[static_cast<std::size_t>(ids[b])]).pos;return saik::Rotate(inv,p-rp);};
        input.currentFeature.leftFootPosition=cp(left); input.currentFeature.rightFootPosition=cp(rightBone); input.currentFeature.hipVelocity=input.gaitEnabled?input.desiredVelocity*input.gaitVelocityScale:input.desiredVelocity; input.state.alive=true; input.state.inControl=true;
        const float raw=*reinterpret_cast<const float*>(kTimerTimeStep); input.dt=std::isfinite(raw)&&raw>0.0f?raw/50.0f:1.0f/60.0f;
        const auto result=g_controller.Step(input); if(result.pose&&result.motionMatching)ApplyPose(work,*h,ids,*result.pose);
    }
    const ik_pipeline::Result footResult=RunIK(entity,*h,work);
    if(g_reactions)g_reactions(entity,work.data(),h->numNodes,&footResult);
    for(std::int32_t i=0;i<h->numNodes;++i)FromMat(matrices[i],work[static_cast<std::size_t>(i)]);
}
void Boundary(CEntity* entity) noexcept {try{RunUnified(entity);}catch(...){DisableAfterException();}}
void __fastcall HookUpdate(CEntity* entity,void* edx) noexcept {const auto original=reinterpret_cast<UpdateRpHAnimFn>(g_hook.entry);if(original)original(entity);if(InterlockedCompareExchange(&g_disabled,0,0)==0){__try{Boundary(entity);}__except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){DisableAfterException();}}(void)edx;}
bool InstallHook(HMODULE self) noexcept {g_self=self;g_api.matrixArray=reinterpret_cast<GetMatrixArrayFn>(kGetMatrixArray);g_api.hierarchyFromClump=reinterpret_cast<GetHierarchyFromSkinClumpFn>(kGetHierarchyFromSkinClump);g_api.boneIdToIndex=reinterpret_cast<BoneIdToIndexFn>(kBoneIdToIndex);g_api.processLineOfSight=reinterpret_cast<ProcessLineOfSightFn>(kProcessLineOfSight); g_api.processVerticalLine=reinterpret_cast<ProcessVerticalLineFn>(kProcessVerticalLine);g_api.isAlive=reinterpret_cast<PedBoolFn>(kPedIsAlive);g_api.isInControl=reinterpret_cast<PedBoolFn>(kPedIsInControl);g_api.isPlayer=reinterpret_cast<PedBoolFn>(kPedIsPlayer);g_api.isInVehicle=&PedIsInVehicle;g_api.cameraPosition=reinterpret_cast<GetGameCamPositionFn>(kCameraGetPosition);HMODULE exe=GetModuleHandleA(nullptr);if(!ik_hook::IsSa10UsModule(exe,kUpdateRpHAnim-kImageBase))return false;g_mutex=CreateMutexA(nullptr,FALSE,"Local\\GTA-SA-Remaster-Unified-Animation-ASI");if(!g_mutex||GetLastError()==ERROR_ALREADY_EXISTS){if(g_mutex){CloseHandle(g_mutex);g_mutex=nullptr;}Log("anim: second ASI refused");return false;}static constexpr std::uint8_t expected[]={0x56,0x8B,0xF1,0x8B,0x46,0x18};if(!ik_hook::InstallJump(reinterpret_cast<void*>(kUpdateRpHAnim),reinterpret_cast<void*>(&HookUpdate),expected,sizeof(expected),g_hook)){Log("anim: hook prologue mismatch or patch failed");CloseHandle(g_mutex);g_mutex=nullptr;return false;}return true;}
void TryInstall(HMODULE self) noexcept {if(InterlockedCompareExchange(&g_installState,1,0)!=0)return;if(InstallHook(self)){InterlockedExchange(&g_installState,2);Log("anim: hook installed");}else InterlockedExchange(&g_installState,3);}
}
extern "C" __declspec(dllexport) void InitializeASI() noexcept {HMODULE self=nullptr;GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCSTR>(&InitializeASI),&self);TryInstall(self);}
extern "C" BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID) noexcept {if(reason==DLL_PROCESS_ATTACH)DisableThreadLibraryCalls(instance);return TRUE;}
