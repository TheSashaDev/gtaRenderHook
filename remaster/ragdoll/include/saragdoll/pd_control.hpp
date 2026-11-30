#pragma once
#include "saragdoll/math.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace saragdoll {
struct PdJointConfig { float stiffness{180.0f}; float damping{26.0f}; float torque_limit{250.0f}; Vec3 inertia{1,1,1}; };
struct PdJointState { float strength{1.0f}; Quat target_local{}; Quat current_local{}; Vec3 angular_velocity{}; };
inline float finite_strength(float value){return clamp_finite(value,0.0f,1.0f);}
inline float fade_strength(float current,float destination,float rate,float dt){const float c=finite_strength(current), t=finite_strength(destination), r=std::max(0.0f,std::isfinite(rate)?rate:0.0f), h=std::max(0.0f,std::isfinite(dt)?dt:0.0f);return c+(t-c)*(1.0f-std::exp(-r*h));}
inline Vec3 explicit_pd_torque(Quat target,Quat current,Vec3 velocity,const PdJointConfig& cfg,float strength=1.0f){
  const Vec3 err=quat_log(shortest(target.normalized()*current.normalized().conjugate())); const Vec3 v=finite_vec(velocity); const float s=finite_strength(strength); const Vec3 raw={cfg.stiffness*err.x-cfg.damping*v.x,cfg.stiffness*err.y-cfg.damping*v.y,cfg.stiffness*err.z-cfg.damping*v.z}; const float lim=std::max(0.0f,std::isfinite(cfg.torque_limit)?cfg.torque_limit:0.0f)*s; return clamp_vec(raw,{-lim,-lim,-lim},{lim,lim,lim});
}
// Tan, Liu & Turk, Stable Proportional-Derivative Controllers (IEEE CG&A 31(4), 2011):
// evaluate the error and velocity at the next Euler state. For diagonal inertia,
// eliminating the implicit next velocity gives the closed-form SPD torque below.
inline Vec3 stable_pd_torque(Quat target,Quat current,Vec3 velocity,const PdJointConfig& cfg,float dt,float strength=1.0f){
  const float h=std::max(0.0f,std::isfinite(dt)?dt:0.0f); const Vec3 e=quat_log(shortest(target.normalized()*current.normalized().conjugate())); const Vec3 v=finite_vec(velocity); const float s=finite_strength(strength); const float k=std::max(0.0f,std::isfinite(cfg.stiffness)?cfg.stiffness:0.0f); const float c=std::max(0.0f,std::isfinite(cfg.damping)?cfg.damping:0.0f); const Vec3 ii={std::max(1.0e-5f,std::isfinite(cfg.inertia.x)?cfg.inertia.x:1.0f),std::max(1.0e-5f,std::isfinite(cfg.inertia.y)?cfg.inertia.y:1.0f),std::max(1.0e-5f,std::isfinite(cfg.inertia.z)?cfg.inertia.z:1.0f)};
  const Vec3 pred=e-v*h; const Vec3 den={1.0f+h*c/ii.x+h*h*k/ii.x,1.0f+h*c/ii.y+h*h*k/ii.y,1.0f+h*c/ii.z+h*h*k/ii.z}; const Vec3 raw={s*(k*pred.x-c*v.x)/den.x,s*(k*pred.y-c*v.y)/den.y,s*(k*pred.z-c*v.z)/den.z}; const float lim=std::max(0.0f,std::isfinite(cfg.torque_limit)?cfg.torque_limit:0.0f)*s; return clamp_vec(raw,{-lim,-lim,-lim},{lim,lim,lim});
}
template<std::size_t N> class PdController { std::array<PdJointConfig,N> config_{}; std::array<float,N> strength_{}; public:
  PdController(){strength_.fill(1.0f);} void set_config(std::size_t i,const PdJointConfig& c){if(i<N)config_[i]=c;} void set_strength(std::size_t i,float s){if(i<N)strength_[i]=finite_strength(s);} float strength(std::size_t i)const{return i<N?strength_[i]:0.0f;}
  void fade(float target,float rate,float dt){for(float& v:strength_)v=fade_strength(v,target,rate,dt);}
  void step(const PdJointState* states,std::size_t count,float dt,Vec3* out_torque)const{if(states==nullptr||out_torque==nullptr)return;const std::size_t n=std::min(N,count);for(std::size_t i=0;i<n;++i)out_torque[i]=stable_pd_torque(states[i].target_local,states[i].current_local,states[i].angular_velocity,config_[i],dt,finite_strength(strength_[i])*finite_strength(states[i].strength));}
};
}
