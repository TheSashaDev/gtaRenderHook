#pragma once
#include "saragdoll/math.hpp"
#include <cmath>
#include <cstddef>
#include <array>
#include <cstdint>
#include <utility>

namespace saragdoll {
// Values verified against gta-reversed/source/game_sa/Enums/eBoneTag.h.
enum class BoneTag : std::int16_t { root=0,pelvis=1,spine=2,spine1=3,neck=4,head=5,
  r_clavicle=21,r_upper_arm=22,r_fore_arm=23,r_hand=24,r_finger=25,r_finger01=26,
  l_clavicle=31,l_upper_arm=32,l_fore_arm=33,l_hand=34,l_finger=35,l_finger01=36,
  l_thigh=41,l_calf=42,l_foot=43,l_toe=44,r_thigh=51,r_calf=52,r_foot=53,r_toe=54 };

enum class PartKind : std::uint8_t { pelvis, spine_chest, head, upper_arm_l, forearm_l, upper_arm_r, forearm_r,
  thigh_l, calf_l, foot_l, thigh_r, calf_r, foot_r, count };
enum class ShapeKind : std::uint8_t { capsule, box };
enum class JointKind : std::uint8_t { swing_twist, hinge };
struct ShapeSpec { ShapeKind kind{ShapeKind::capsule}; float length{}, radius{}, width{}, depth{}; Mat3 inertia{}; };
struct PartSpec { PartKind kind{}; BoneTag bone{}; BoneTag parent_bone{}; Vec3 center{}; Vec3 endpoint_a{}, endpoint_b{}; ShapeSpec shape{}; float mass_fraction{}; float mass{}; };
struct JointLimits { float swing_normal{}, swing_plane{}, twist_min{}, twist_max{}; float hinge_min{}, hinge_max{}; };
struct JointFrame { JointKind kind{}; PartKind parent{}, child{}; Vec3 anchor{}; Vec3 axis{}; Vec3 plane{}; Quat parent_to_child{}; JointLimits limits{}; };
struct RagdollDefinition { static constexpr std::size_t max_parts=13, max_joints=12; std::array<PartSpec,max_parts> parts{}; std::size_t part_count{}; std::array<JointFrame,max_joints> joints{}; std::size_t joint_count{}; float total_mass{75.0f}; };

// Winter, Biomechanics and Motor Control of Human Movement, 4e, Table 4.1:
// hand .006, forearm .016, upper arm .028, foot .0145, thigh .100,
// leg .0465, head+neck .081, thorax .216, abdomen .139, pelvis .142.
// We model the specified no-hand rig; calf is leg minus foot. Values are normalized
// over those modeled segments (the source table has unmodeled hands/shoulder mass).
inline constexpr std::array<float,13> winter_modeled_weights{{
  0.142f, 0.216f+0.139f, 0.081f, 0.028f,0.016f,0.028f,0.016f,
  0.100f,0.0465f-0.0145f,0.0145f,0.100f,0.0465f-0.0145f,0.0145f }};
inline constexpr float winter_sum(){float s=0.0f;for(float v:winter_modeled_weights)s+=v;return s;}
inline constexpr float winter_mass_fraction(std::size_t i){return winter_modeled_weights[i]/winter_sum();}

inline float segment_radius(float len,float scale){return std::max(0.012f,std::max(0.005f,len*scale));}
inline Mat3 capsule_inertia(float mass,float radius,float cyl_length){
  const float pi=3.14159265358979323846f; const float cyl=pi*radius*radius*std::max(0.0f,cyl_length); const float ball=4.0f*pi*radius*radius*radius/3.0f; const float sum=cyl+ball;
  const float mc=mass*(sum>0.0f?cyl/sum:0.5f), mb=mass-mc; const float ia=0.5f*mc*radius*radius+0.4f*mb*radius*radius;
  const float h=std::max(0.0f,cyl_length); const float ip=mc*(h*h/12.0f+radius*radius/4.0f)+mb*(0.4f*radius*radius+h*h/4.0f);
  return Mat3::diagonal({ip,ia,ip}); // local Y is capsule axis
}
inline Mat3 box_inertia(float mass,Vec3 size){return Mat3::diagonal({mass*(size.y*size.y+size.z*size.z)/12.0f,mass*(size.x*size.x+size.z*size.z)/12.0f,mass*(size.x*size.x+size.y*size.y)/12.0f});}

struct ActivationPose { std::array<Vec3,55> position{}; std::array<Quat,55> rotation{}; std::array<bool,55> valid{}; };
inline Vec3 pose_pos(const ActivationPose& p,BoneTag b){const auto i=static_cast<std::size_t>(static_cast<std::int16_t>(b));return p.valid[i]?finite_vec(p.position[i]):Vec3{};}
inline Quat pose_rot(const ActivationPose& p,BoneTag b){const auto i=static_cast<std::size_t>(static_cast<std::int16_t>(b));return p.valid[i]&&finite_quat(p.rotation[i])?p.rotation[i].normalized():Quat::identity();}
inline PartSpec make_part(PartKind kind,BoneTag bone,BoneTag parent,const ActivationPose& pose,float fraction,float mass){
  const Vec3 a=pose_pos(pose,parent), b=pose_pos(pose,bone); const Vec3 d=b-a; const float len=std::max(0.02f,length(d)); PartSpec out{};out.kind=kind;out.bone=bone;out.parent_bone=parent;out.endpoint_a=a;out.endpoint_b=b;out.center=(a+b)*0.5f;out.mass_fraction=fraction;out.mass=mass*fraction;
  if(kind==PartKind::pelvis||kind==PartKind::spine_chest||kind==PartKind::head){out.shape.kind=ShapeKind::box;out.shape.width=std::max(0.08f,len*0.7f);out.shape.length=std::max(0.08f,len);out.shape.depth=out.shape.width*0.65f;out.shape.inertia=box_inertia(out.mass,{out.shape.width,out.shape.length,out.shape.depth});}
  else {out.shape.kind=ShapeKind::capsule;out.shape.length=len;out.shape.radius=segment_radius(len,kind==PartKind::foot_l||kind==PartKind::foot_r?0.28f:0.18f);out.shape.inertia=capsule_inertia(out.mass,out.shape.radius,std::max(0.0f,len-2.0f*out.shape.radius));}
  return out;
}
inline JointFrame make_joint(JointKind kind,PartKind parent,PartKind child,BoneTag ptag,BoneTag ctag,const ActivationPose& pose,JointLimits limits){
  const Vec3 anchor=pose_pos(pose,ctag); const Vec3 axis=safe_unit(pose_pos(pose,ctag)-pose_pos(pose,ptag),{0,1,0}); const Vec3 plane=std::abs(axis.y)<0.9f?safe_unit(cross(axis,{0,1,0}),{1,0,0}):safe_unit(cross(axis,{1,0,0}),{0,0,1}); const Quat rel=pose_rot(pose,ptag).conjugate()*pose_rot(pose,ctag);
  return {kind,parent,child,anchor,axis,plane,rel.normalized(),limits};
}
inline RagdollDefinition build_definition(const ActivationPose& pose,float total_mass=75.0f){
  RagdollDefinition d{}; d.total_mass=std::isfinite(total_mass)&&total_mass>0.0f?total_mass:75.0f;
  const auto add=[&](PartKind k,BoneTag b,BoneTag p){const auto i=d.part_count;d.parts[i]=make_part(k,b,p,pose,winter_mass_fraction(i),d.total_mass);++d.part_count;};
  add(PartKind::pelvis,BoneTag::pelvis,BoneTag::root); add(PartKind::spine_chest,BoneTag::spine1,BoneTag::pelvis); add(PartKind::head,BoneTag::head,BoneTag::neck);
  add(PartKind::upper_arm_l,BoneTag::l_upper_arm,BoneTag::l_clavicle); add(PartKind::forearm_l,BoneTag::l_fore_arm,BoneTag::l_upper_arm); add(PartKind::upper_arm_r,BoneTag::r_upper_arm,BoneTag::r_clavicle); add(PartKind::forearm_r,BoneTag::r_fore_arm,BoneTag::r_upper_arm);
  add(PartKind::thigh_l,BoneTag::l_thigh,BoneTag::pelvis); add(PartKind::calf_l,BoneTag::l_calf,BoneTag::l_thigh); add(PartKind::foot_l,BoneTag::l_foot,BoneTag::l_calf); add(PartKind::thigh_r,BoneTag::r_thigh,BoneTag::pelvis); add(PartKind::calf_r,BoneTag::r_calf,BoneTag::r_thigh); add(PartKind::foot_r,BoneTag::r_foot,BoneTag::r_calf);
  const JointLimits free{0.8f,0.8f,-0.65f,0.65f,0,0}; const JointLimits knee{0,0,0,0,-0.10f,2.55f}; const JointLimits elbow{0,0,0,0,-2.35f,0.10f};
  auto addj=[&](JointFrame j){d.joints[d.joint_count++]=j;};
  addj(make_joint(JointKind::swing_twist,PartKind::pelvis,PartKind::spine_chest,BoneTag::pelvis,BoneTag::spine1,pose,{0.35f,0.35f,-0.35f,0.35f,0,0}));
  addj(make_joint(JointKind::swing_twist,PartKind::spine_chest,PartKind::head,BoneTag::neck,BoneTag::head,pose,{0.55f,0.55f,-0.65f,0.65f,0,0}));
  addj(make_joint(JointKind::swing_twist,PartKind::pelvis,PartKind::thigh_l,BoneTag::pelvis,BoneTag::l_thigh,pose,free)); addj(make_joint(JointKind::hinge,PartKind::thigh_l,PartKind::calf_l,BoneTag::l_thigh,BoneTag::l_calf,pose,knee)); addj(make_joint(JointKind::hinge,PartKind::calf_l,PartKind::foot_l,BoneTag::l_calf,BoneTag::l_foot,pose,{-0.7f,0,0,0,-0.75f,0.55f}));
  addj(make_joint(JointKind::swing_twist,PartKind::pelvis,PartKind::thigh_r,BoneTag::pelvis,BoneTag::r_thigh,pose,free)); addj(make_joint(JointKind::hinge,PartKind::thigh_r,PartKind::calf_r,BoneTag::r_thigh,BoneTag::r_calf,pose,knee)); addj(make_joint(JointKind::hinge,PartKind::calf_r,PartKind::foot_r,BoneTag::r_calf,BoneTag::r_foot,pose,{-0.7f,0,0,0,-0.75f,0.55f}));
  addj(make_joint(JointKind::swing_twist,PartKind::spine_chest,PartKind::upper_arm_l,BoneTag::spine1,BoneTag::l_upper_arm,pose,{1.2f,1.2f,-1.4f,1.0f,0,0})); addj(make_joint(JointKind::hinge,PartKind::upper_arm_l,PartKind::forearm_l,BoneTag::l_upper_arm,BoneTag::l_fore_arm,pose,elbow));
  addj(make_joint(JointKind::swing_twist,PartKind::spine_chest,PartKind::upper_arm_r,BoneTag::spine1,BoneTag::r_upper_arm,pose,{1.2f,1.2f,-1.4f,1.0f,0,0})); addj(make_joint(JointKind::hinge,PartKind::upper_arm_r,PartKind::forearm_r,BoneTag::r_upper_arm,BoneTag::r_fore_arm,pose,elbow));
  return d;
}
inline float hinge_clamp(float a,const JointLimits& l){return clamp_finite(a,l.hinge_min,l.hinge_max);}
inline Vec3 swing_twist_clamp(Vec3 e,const JointLimits& l){return {clamp_finite(e.x,-l.swing_normal,l.swing_normal),clamp_finite(e.y,-l.swing_plane,l.swing_plane),clamp_finite(e.z,l.twist_min,l.twist_max)};}
inline Quat clamp_joint_error(Quat q,const JointFrame& j){const Vec3 e=quat_log(q);return quat_exp(j.kind==JointKind::hinge?Vec3{0,0,clamp_finite(e.z,j.limits.hinge_min,j.limits.hinge_max)}:swing_twist_clamp(e,j.limits));}
}
