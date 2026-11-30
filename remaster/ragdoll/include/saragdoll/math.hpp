#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace saragdoll {
struct Vec3 { float x{}, y{}, z{};
  constexpr Vec3() = default; constexpr Vec3(float ax,float ay,float az):x(ax),y(ay),z(az){}
  constexpr Vec3 operator+(Vec3 b) const{return {x+b.x,y+b.y,z+b.z};}
  constexpr Vec3 operator-(Vec3 b) const{return {x-b.x,y-b.y,z-b.z};}
  constexpr Vec3 operator-() const{return {-x,-y,-z};}
  constexpr Vec3 operator*(float s) const{return {x*s,y*s,z*s};}
  constexpr Vec3 operator/(float s) const{return {x/s,y/s,z/s};}
  Vec3& operator+=(Vec3 b){x+=b.x;y+=b.y;z+=b.z;return *this;} Vec3& operator-=(Vec3 b){x-=b.x;y-=b.y;z-=b.z;return *this;}
}; inline constexpr Vec3 operator*(float s,Vec3 v){return v*s;}
inline constexpr float dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline constexpr Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float length_sq(Vec3 a){return dot(a,a);} inline float length(Vec3 a){return std::sqrt(length_sq(a));}
inline Vec3 safe_unit(Vec3 a,Vec3 fallback={1,0,0}) { const float n=length(a); return std::isfinite(n)&&n>1.0e-6f ? a/n : fallback; }
inline Vec3 finite_vec(Vec3 a){ return {std::isfinite(a.x)?a.x:0.0f,std::isfinite(a.y)?a.y:0.0f,std::isfinite(a.z)?a.z:0.0f}; }
struct Quat { float w{1}, x{}, y{}, z{};
  constexpr Quat()=default; constexpr Quat(float aw,float ax,float ay,float az):w(aw),x(ax),y(ay),z(az){}
  static constexpr Quat identity(){return {1,0,0,0};}
  Quat operator*(Quat b)const{return {w*b.w-x*b.x-y*b.y-z*b.z,w*b.x+x*b.w+y*b.z-z*b.y,w*b.y-x*b.z+y*b.w+z*b.x,w*b.z+x*b.y-y*b.x+z*b.w};}
  Quat conjugate()const{return {w,-x,-y,-z};} Quat operator-()const{return {-w,-x,-y,-z};}
  Quat normalized()const{const float n=std::sqrt(w*w+x*x+y*y+z*z); return std::isfinite(n)&&n>1e-8f?Quat{w/n,x/n,y/n,z/n}:identity();}
  Vec3 rotate(Vec3 v)const{const Vec3 qv{x,y,z}; return v + 2.0f*cross(qv,cross(qv,v)+w*v);}
}; inline float qdot(Quat a,Quat b){return a.w*b.w+a.x*b.x+a.y*b.y+a.z*b.z;}
inline Quat shortest(Quat q){return q.w<0.0f ? -q:q;}
inline Vec3 quat_log(Quat q){q=shortest(q.normalized()); const float s=std::sqrt(std::max(0.0f,q.x*q.x+q.y*q.y+q.z*q.z)); if(s<1e-7f)return {2*q.x,2*q.y,2*q.z}; const float angle=2.0f*std::atan2(s,std::max(-1.0f,std::min(1.0f,q.w))); return {q.x*(angle/s),q.y*(angle/s),q.z*(angle/s)};}
inline Quat quat_exp(Vec3 v){const float a=length(v); if(a<1e-7f)return Quat{1,v.x*0.5f,v.y*0.5f,v.z*0.5f}.normalized(); const float h=0.5f*a; const float k=std::sin(h)/a; return {std::cos(h),v.x*k,v.y*k,v.z*k};}
struct Mat3 { float m[3][3]{}; static Mat3 diagonal(Vec3 v){Mat3 r{};r.m[0][0]=v.x;r.m[1][1]=v.y;r.m[2][2]=v.z;return r;} };
inline bool finite_quat(Quat q){return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z);}
inline float clamp_finite(float v,float lo,float hi){if(!std::isfinite(v))return 0.0f;return std::max(lo,std::min(hi,v));}
inline Vec3 clamp_vec(Vec3 v,Vec3 lo,Vec3 hi){return {clamp_finite(v.x,lo.x,hi.x),clamp_finite(v.y,lo.y,hi.y),clamp_finite(v.z,lo.z,hi.z)};}
}
