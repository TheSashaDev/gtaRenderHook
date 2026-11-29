#pragma once
#include <array>

namespace samm {
struct SaBoneDefinition { const char* name; int id; };
// gta-reversed eBoneTag.h, game_sa. These are BoneTag IDs, not RenderWare
// hierarchy indices; the IK layer's pelvis/leg IDs are 1 and 41..44/51..54.
inline constexpr std::array<SaBoneDefinition, 26U> kSaPedBones{{
    {"Root", 0}, {"Pelvis", 1}, {"Spine", 2}, {"Spine1", 3}, {"Neck", 4}, {"Head", 5},
    {"R_Clavicle", 21}, {"R_UpperArm", 22}, {"R_ForeArm", 23}, {"R_Hand", 24}, {"R_Finger", 25}, {"R_Finger01", 26},
    {"L_Clavicle", 31}, {"L_UpperArm", 32}, {"L_ForeArm", 33}, {"L_Hand", 34}, {"L_Finger", 35}, {"L_Finger01", 36},
    {"L_Thigh", 41}, {"L_Calf", 42}, {"L_Foot", 43}, {"L_Toe0", 44},
    {"R_Thigh", 51}, {"R_Calf", 52}, {"R_Foot", 53}, {"R_Toe0", 54},
}};
} // namespace samm
