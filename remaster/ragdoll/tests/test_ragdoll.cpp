#include "saragdoll/ragdoll_def.hpp"
#include "saragdoll/pd_control.hpp"
#include "saragdoll/col_converter.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace saragdoll;
static bool close_enough(float a,float b,float e=1e-4f){return std::fabs(a-b)<=e;}
static void check(bool v,const char* s){if(!v){std::cerr<<"FAIL: "<<s<<"\n";std::abort();}}
static float angle_x(Quat q){return quat_log(q).x;}
int main(){
  float sum=0;for(float v:winter_modeled_weights)sum+=v/winter_sum();check(close_enough(sum,1.0f,1e-5f),"mass fractions sum to one");
  const Mat3 ci=capsule_inertia(3.0f,0.12f,0.5f), bi=box_inertia(3.0f,{0.3f,0.5f,0.7f});for(int i=0;i<3;++i){check(std::isfinite(ci.m[i][i])&&ci.m[i][i]>0.0f,"capsule inertia positive");check(std::isfinite(bi.m[i][i])&&bi.m[i][i]>0.0f,"box inertia positive");}
  ActivationPose pose{};for(std::size_t i=0;i<pose.valid.size();++i){pose.valid[i]=true;pose.rotation[i]=Quat::identity();pose.position[i]={0.0f,static_cast<float>(i)*0.04f,0.0f};}const auto def=build_definition(pose);check(def.part_count==RagdollDefinition::max_parts,"part count");for(std::size_t i=0;i<def.joint_count;++i)check(length(quat_log(def.joints[i].parent_to_child.conjugate()*def.joints[i].parent_to_child))<1e-5f,"activation frame zero violation");
  const JointLimits lim{0.5f,0.4f,-0.2f,0.3f,0,0};const Vec3 ce=swing_twist_clamp({2,-2,2},lim);check(close_enough(ce.x,0.5f)&&close_enough(ce.y,-0.4f)&&close_enough(ce.z,0.3f),"swing twist clamp");check(close_enough(hinge_clamp(9.0f,{0,0,0,0,-1,2}),2.0f),"hinge clamp");
  PdJointConfig cfg{};cfg.stiffness=100.0f;cfg.damping=20.0f;cfg.torque_limit=100000.0f;cfg.inertia={1,1,1}; Quat target=quat_exp({1,0,0}); Quat state=Quat::identity();Vec3 vel{};float previous=0;for(int i=0;i<50;++i){const Vec3 t=stable_pd_torque(target,state,vel,cfg,0.25f);vel+=t*0.25f;state=(quat_exp(vel*0.25f)*state).normalized();const float a=angle_x(state);check(a>=previous-1e-4f&&a<=1.0002f,"SPD 1DOF stable monotonic");previous=a;}check(std::fabs(previous-1.0f)<0.01f,"SPD 1DOF converges");
  Quat state3=Quat::identity();Vec3 vel3{};const Quat target3=quat_exp({0.7f,-0.4f,0.3f});for(int i=0;i<80;++i){const Vec3 t=stable_pd_torque(target3,state3,vel3,cfg,0.25f);vel3+=t*0.25f;state3=(quat_exp(vel3*0.25f)*state3).normalized();check(length(quat_log(shortest(target3*state3.conjugate())))<1.2f,"SPD 3DOF bounded");}check(length(quat_log(shortest(target3*state3.conjugate())))<0.02f,"SPD 3DOF converges");
  Quat explicit_state=Quat::identity();Vec3 explicit_vel{};for(int i=0;i<3;++i){const Vec3 t=explicit_pd_torque(target,explicit_state,explicit_vel,cfg);explicit_vel+=t*0.5f;explicit_state=(quat_exp(explicit_vel*0.5f)*explicit_state).normalized();}check(std::fabs(angle_x(explicit_state)-1.0f)>0.1f,"explicit PD shows large-dt instability");
  PdController<2> ctl;ctl.set_strength(0,1);ctl.set_strength(1,0);ctl.fade(0.5f,100.0f,0.1f);check(ctl.strength(0)<1.0f&&ctl.strength(0)>0.5f,"strength fade");PdJointState bad{};bad.target_local={std::numeric_limits<float>::quiet_NaN(),0,0,0};bad.current_local=Quat::identity();bad.angular_velocity={std::numeric_limits<float>::infinity(),0,0};Vec3 out{};ctl.step(&bad,1,0.016f,&out);check(std::isfinite(out.x)&&std::isfinite(out.y)&&std::isfinite(out.z),"NaN inf safe");
  const ColCompressedVertex verts[]={{0,0,0},{2,0,0},{0,2,0},{0,0,2}};const ColTriangle tris[]={{0,1,2},{0,2,3},{0,0,1}};const ColMeshInput input{{1,2,3},{0.5f,0.5f,0.5f},verts,4,tris,3};const MeshData mesh=convert_col_triangle_mesh(input);check(mesh.vertices.size()==4&&mesh.indices.size()==6&&close_enough(mesh.vertices[1].x,2.0f),"COL compressed mesh");ColMeshCache cache;check(cache.get_or_build(7,input).indices.size()==6&&cache.size()==1,"COL cache");std::cout<<"saragdoll tests: PASS\n";return 0;
}
