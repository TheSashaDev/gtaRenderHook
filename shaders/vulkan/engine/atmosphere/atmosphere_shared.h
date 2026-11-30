#ifndef GTA_ATMOSPHERE_SHARED_H
#define GTA_ATMOSPHERE_SHARED_H

/* Shared equations. Define ATMOSPHERE_CPP for the C++ test/reference shim. */
#ifdef ATMOSPHERE_CPP
#define ATM_INLINE inline
#define ATM_FLOAT(x) x##F
#include <algorithm>
#include <cmath>
#include <cstdint>
struct vec2 { float x; float y; vec2():x(ATM_FLOAT(0.0)),y(ATM_FLOAT(0.0)){} vec2(float a,float b):x(a),y(b){} explicit vec2(float a):x(a),y(a){} };
struct vec3 { float x; float y; float z; vec3():x(ATM_FLOAT(0.0)),y(ATM_FLOAT(0.0)),z(ATM_FLOAT(0.0)){} vec3(float a,float b,float c):x(a),y(b),z(c){} explicit vec3(float a):x(a),y(a),z(a){} };
struct vec4 { float x; float y; float z; float w; vec4():x(ATM_FLOAT(0.0)),y(ATM_FLOAT(0.0)),z(ATM_FLOAT(0.0)),w(ATM_FLOAT(0.0)){} vec4(float a,float b,float c,float d):x(a),y(b),z(c),w(d){} vec4(const vec3& a,float d):x(a.x),y(a.y),z(a.z),w(d){} };
struct mat3 { float m[9]; mat3():m{ATM_FLOAT(1.0),ATM_FLOAT(0.0),ATM_FLOAT(0.0),ATM_FLOAT(0.0),ATM_FLOAT(1.0),ATM_FLOAT(0.0),ATM_FLOAT(0.0),ATM_FLOAT(0.0),ATM_FLOAT(1.0)}{} };
ATM_INLINE vec2 operator+(vec2 a,vec2 b){return vec2(a.x+b.x,a.y+b.y);} ATM_INLINE vec2 operator-(vec2 a,vec2 b){return vec2(a.x-b.x,a.y-b.y);} ATM_INLINE vec2 operator*(vec2 a,float b){return vec2(a.x*b,a.y*b);} ATM_INLINE vec2 operator*(float b,vec2 a){return a*b;}
ATM_INLINE vec3 operator+(vec3 a,vec3 b){return vec3(a.x+b.x,a.y+b.y,a.z+b.z);} ATM_INLINE vec3 operator-(vec3 a,vec3 b){return vec3(a.x-b.x,a.y-b.y,a.z-b.z);} ATM_INLINE vec3 operator-(vec3 a){return vec3(-a.x,-a.y,-a.z);} ATM_INLINE vec3 operator*(vec3 a,float b){return vec3(a.x*b,a.y*b,a.z*b);} ATM_INLINE vec3 operator*(float b,vec3 a){return a*b;} ATM_INLINE vec3 operator/(vec3 a,float b){return vec3(a.x/b,a.y/b,a.z/b);} ATM_INLINE vec3 operator*(vec3 a,vec3 b){return vec3(a.x*b.x,a.y*b.y,a.z*b.z);} ATM_INLINE vec3 operator/(vec3 a,vec3 b){return vec3(a.x/b.x,a.y/b.y,a.z/b.z);} ATM_INLINE vec3 max(vec3 a,vec3 b){return vec3((std::max)(a.x,b.x),(std::max)(a.y,b.y),(std::max)(a.z,b.z));}
ATM_INLINE vec4 operator+(vec4 a,vec4 b){return vec4(a.x+b.x,a.y+b.y,a.z+b.z,a.w+b.w);} ATM_INLINE vec4 operator*(vec4 a,float b){return vec4(a.x*b,a.y*b,a.z*b,a.w*b);} ATM_INLINE vec4 operator/(vec4 a,float b){return vec4(a.x/b,a.y/b,a.z/b,a.w/b);}
ATM_INLINE float dot(vec2 a,vec2 b){return a.x*b.x+a.y*b.y;} ATM_INLINE float dot(vec3 a,vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;} ATM_INLINE float dot(vec4 a,vec4 b){return a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;}
ATM_INLINE float length(vec3 a){return std::sqrt(dot(a,a));} ATM_INLINE float length(vec2 a){return std::sqrt(dot(a,a));} ATM_INLINE vec3 normalize(vec3 a){const float l=length(a);return l>ATM_FLOAT(1.0e-7)?a/l:vec3(ATM_FLOAT(0.0),ATM_FLOAT(0.0),ATM_FLOAT(1.0));} ATM_INLINE vec2 normalize(vec2 a){const float l=length(a);return l>ATM_FLOAT(1.0e-7)?a*(ATM_FLOAT(1.0)/l):vec2(ATM_FLOAT(0.0),ATM_FLOAT(0.0));}
ATM_INLINE float clamp(float x,float a,float b){return (std::max)(a,(std::min)(b,x));} ATM_INLINE vec3 clamp(vec3 x,float a,float b){return vec3(clamp(x.x,a,b),clamp(x.y,a,b),clamp(x.z,a,b));} ATM_INLINE float mix(float a,float b,float t){return a*(ATM_FLOAT(1.0)-t)+b*t;} ATM_INLINE vec3 mix(vec3 a,vec3 b,float t){return a*(ATM_FLOAT(1.0)-t)+b*t;} ATM_INLINE float fract(float x){return x-std::floor(x);} ATM_INLINE vec3 max(vec3 a,float b){return vec3((std::max)(a.x,b),(std::max)(a.y,b),(std::max)(a.z,b));} ATM_INLINE float max(float a,float b){return (std::max)(a,b);} ATM_INLINE float min(float a,float b){return (std::min)(a,b);} ATM_INLINE float abs(float a){return std::fabs(a);} ATM_INLINE float exp(float a){return std::exp(a);} ATM_INLINE vec3 exp(vec3 a){return vec3(std::exp(a.x),std::exp(a.y),std::exp(a.z));} ATM_INLINE float exp2(float a){return std::exp2(a);} ATM_INLINE float pow(float a,float b){return std::pow(a,b);} ATM_INLINE float sin(float a){return std::sin(a);} ATM_INLINE float asin(float a){return std::asin(a);} ATM_INLINE float cos(float a){return std::cos(a);} ATM_INLINE float sqrt(float a){return std::sqrt(a);} ATM_INLINE float floor(float a){return std::floor(a);} ATM_INLINE float sign(float a){return static_cast<float>((a>ATM_FLOAT(0.0))?1:((a<ATM_FLOAT(0.0))?-1:0));} ATM_INLINE float step(float edge,float x){return x<edge?ATM_FLOAT(0.0):ATM_FLOAT(1.0);} ATM_INLINE float smoothstep(float a,float b,float x){const float t=clamp((x-a)/(b-a),ATM_FLOAT(0.0),ATM_FLOAT(1.0));return t*t*(ATM_FLOAT(3.0)-ATM_FLOAT(2.0)*t);}
#else
#define ATM_INLINE
#define ATM_FLOAT(x) x
#endif
#ifdef ATMOSPHERE_CPP
#define ATM_PI ATM_FLOAT(3.14159265358979323846)
#define ATM_ATAN2(y,x) std::atan2((y),(x))
#else
#define ATM_PI ATM_FLOAT(3.14159265358979323846)
#define ATM_ATAN2(y,x) atan((y),(x))
#endif

struct AtmosphereParams {
    vec3 planet_center; float bottom_radius;
    float top_radius; float rayleigh_scale_height; float mie_scale_height; float ozone_center_height;
    vec3 rayleigh_scattering; float mie_scattering;
    vec3 mie_absorption; float mie_g;
    vec3 ozone_absorption; float ozone_width;
    vec3 ground_albedo; float exposure;
};
struct AtmosphereUniforms {
    vec3 sun_direction; float sun_angular_radius;
    vec3 sun_radiance; float artistic_tint;
    vec3 haze_color; float haze_density;
    vec3 camera_position; float fog_height;
    float cloud_coverage; float cloud_type; float precipitation; float time_seconds;
};
struct Ray { vec3 origin; vec3 direction; };
struct CloudWeather { float coverage; float type_value; float precipitation; float storm; };

ATM_INLINE float atm_safe_sqrt(float v) { return sqrt(max(v,ATM_FLOAT(0.0))); }
ATM_INLINE float atm_safe_rcp(float v) { return abs(v)>ATM_FLOAT(1.0e-7)?ATM_FLOAT(1.0)/v:ATM_FLOAT(0.0); }
ATM_INLINE vec3 atm_safe_normalize(vec3 v) { return dot(v,v)>ATM_FLOAT(1.0e-14)?normalize(v):vec3(ATM_FLOAT(0.0),ATM_FLOAT(0.0),ATM_FLOAT(1.0)); }
ATM_INLINE float atm_rayleigh_phase(float cosine) { return ATM_FLOAT(3.0)/(ATM_FLOAT(16.0)*ATM_PI)*(ATM_FLOAT(1.0)+cosine*cosine); }
ATM_INLINE float atm_hg_phase(float cosine,float anisotropy) {
    const float a=ATM_FLOAT(1.0)-anisotropy*anisotropy;
    const float den=ATM_FLOAT(1.0)+anisotropy*anisotropy-ATM_FLOAT(2.0)*anisotropy*cosine;
    return a/(ATM_FLOAT(4.0)*ATM_PI*pow(max(den,ATM_FLOAT(1.0e-5)),ATM_FLOAT(1.5)));
}
ATM_INLINE float atm_dual_lobe_phase(float cosine) { return ATM_FLOAT(0.85)*atm_hg_phase(cosine,ATM_FLOAT(0.70))+ATM_FLOAT(0.15)*atm_hg_phase(cosine,-ATM_FLOAT(0.30)); }
ATM_INLINE float atm_ozone_density(float height,AtmosphereParams p) { return max(ATM_FLOAT(1.0)-abs(height-p.ozone_center_height)/max(p.ozone_width,ATM_FLOAT(1.0)),ATM_FLOAT(0.0)); }
ATM_INLINE float atm_rayleigh_density(float height,AtmosphereParams p) { return exp(-max(height,ATM_FLOAT(0.0))/max(p.rayleigh_scale_height,ATM_FLOAT(1.0))); }
ATM_INLINE float atm_mie_density(float height,AtmosphereParams p) { return exp(-max(height,ATM_FLOAT(0.0))/max(p.mie_scale_height,ATM_FLOAT(1.0))); }
ATM_INLINE vec3 atm_extinction(float height,AtmosphereParams p) {
    return p.rayleigh_scattering*atm_rayleigh_density(height,p)+vec3(p.mie_scattering)*atm_mie_density(height,p)+p.mie_absorption*atm_mie_density(height,p)+p.ozone_absorption*atm_ozone_density(height,p);
}
ATM_INLINE float atm_ray_sphere_near(vec3 origin,vec3 direction,vec3 center,float radius) {
    const vec3 q=origin-center; const float b=dot(q,direction); const float c=dot(q,q)-radius*radius; const float disc=b*b-c;
    if(disc<ATM_FLOAT(0.0)) { return -ATM_FLOAT(1.0); } const float root=atm_safe_sqrt(disc); const float a=-b-root; const float d=-b+root; return a>=ATM_FLOAT(0.0)?a:(d>ATM_FLOAT(0.0)?d:-ATM_FLOAT(1.0));
}
ATM_INLINE float atm_segment_to_top(vec3 origin,vec3 direction,AtmosphereParams p) { const float top=atm_ray_sphere_near(origin,direction,p.planet_center,p.top_radius); const float ground=atm_ray_sphere_near(origin,direction,p.planet_center,p.bottom_radius); return ground>=ATM_FLOAT(0.0)?min(top,ground):top; }
ATM_INLINE vec3 atm_optical_depth(vec3 origin,vec3 direction,float distance,AtmosphereParams p) {
    const int steps=24; vec3 accum=vec3(ATM_FLOAT(0.0));
    for(int i=0;i<steps;i++){const float t=(float(i)+ATM_FLOAT(0.5))/float(steps)*distance; const vec3 x=origin+direction*t; const float h=length(x-p.planet_center)-p.bottom_radius; accum=accum+atm_extinction(h,p);}
    return max(accum*distance/float(steps),vec3(ATM_FLOAT(0.0)));
}
ATM_INLINE vec3 atm_transmittance(vec3 origin,vec3 direction,float distance,AtmosphereParams p) { return exp(-atm_optical_depth(origin,direction,distance,p)); }
ATM_INLINE vec2 atm_transmittance_uv_from_height_cosine(float height,float cosine,AtmosphereParams p) {
    const float h=clamp(height/(p.top_radius-p.bottom_radius),ATM_FLOAT(0.0),ATM_FLOAT(1.0)); const float mu=clamp(cosine,-ATM_FLOAT(1.0),ATM_FLOAT(1.0)); return vec2(clamp(ATM_FLOAT(0.5)+ATM_FLOAT(0.5)*mu,ATM_FLOAT(0.0),ATM_FLOAT(1.0)),h);
}
ATM_INLINE vec2 atm_height_cosine_from_transmittance_uv(vec2 uv,AtmosphereParams p) { return vec2(mix(ATM_FLOAT(0.0),p.top_radius-p.bottom_radius,clamp(uv.y,ATM_FLOAT(0.0),ATM_FLOAT(1.0))),clamp(uv.x*ATM_FLOAT(2.0)-ATM_FLOAT(1.0),-ATM_FLOAT(1.0),ATM_FLOAT(1.0))); }
ATM_INLINE vec2 atm_skyview_uv_from_direction(vec3 direction) { const vec3 d=atm_safe_normalize(direction); const float latitude=asin(clamp(d.z,-ATM_FLOAT(1.0),ATM_FLOAT(1.0))); const float v=ATM_FLOAT(0.5)+ATM_FLOAT(0.5)*sign(latitude)*sqrt(abs(latitude)/(ATM_FLOAT(0.5)*ATM_PI)); return vec2(ATM_FLOAT(0.5)+ATM_FLOAT(0.5)*ATM_ATAN2(d.y,d.x)/ATM_PI,clamp(v,ATM_FLOAT(0.0),ATM_FLOAT(1.0))); }
ATM_INLINE vec3 atm_direction_from_skyview_uv(vec2 uv) { const float a=(uv.x*ATM_FLOAT(2.0)-ATM_FLOAT(1.0))*ATM_PI; const float q=clamp(ATM_FLOAT(2.0)*uv.y-ATM_FLOAT(1.0),-ATM_FLOAT(1.0),ATM_FLOAT(1.0)); const float latitude=sign(q)*(ATM_FLOAT(0.5)*ATM_PI)*q*q; const float z=sin(latitude); const float r=atm_safe_sqrt(ATM_FLOAT(1.0)-z*z); return vec3(cos(a)*r,sin(a)*r,z); }

ATM_INLINE vec3 atm_sun_disk(vec3 view_direction,vec3 sun_direction,vec3 color,float angular_radius) {
    if(sun_direction.z<=ATM_FLOAT(0.0)) return vec3(ATM_FLOAT(0.0));
    const float c=dot(atm_safe_normalize(view_direction),atm_safe_normalize(sun_direction)); const float limb=clamp((c-cos(angular_radius))/(ATM_FLOAT(1.0)-cos(angular_radius)),ATM_FLOAT(0.0),ATM_FLOAT(1.0)); const float limb_darkening=limb*(ATM_FLOAT(0.65)+ATM_FLOAT(0.35)*limb); return color*limb_darkening;
}
ATM_INLINE vec3 atm_sky_radiance(vec3 camera,vec3 direction,AtmosphereParams p,AtmosphereUniforms u) {
    const float top=atm_segment_to_top(camera,direction,p); if(top<=ATM_FLOAT(0.0))return vec3(ATM_FLOAT(0.0));
    const vec3 tr=atm_transmittance(camera,direction,top,p); const float mu=dot(direction,u.sun_direction); const float sun_visible=step(ATM_FLOAT(0.0),u.sun_direction.z); const vec3 ray=p.rayleigh_scattering*atm_rayleigh_phase(mu)*ATM_FLOAT(0.00004)*sun_visible; const vec3 mie=vec3(p.mie_scattering)*atm_hg_phase(mu,p.mie_g)*ATM_FLOAT(0.0004)*sun_visible; const vec3 tint=mix(vec3(ATM_FLOAT(1.0)),u.haze_color,clamp(u.artistic_tint,ATM_FLOAT(0.0),ATM_FLOAT(1.0))); return (ray+mie)*u.sun_radiance*tr*tint+atm_sun_disk(direction,u.sun_direction,u.sun_radiance,u.sun_angular_radius);
}
ATM_INLINE float atm_height_fog_transmittance(float height,float distance,float density,float falloff) { const float local=density*exp(-max(height,ATM_FLOAT(0.0))/max(falloff,ATM_FLOAT(1.0))); return exp(-max(local*distance,ATM_FLOAT(0.0))); }
ATM_INLINE vec3 atm_aerial_perspective(vec3 color,float distance,float height,AtmosphereUniforms u) { const float tr=atm_height_fog_transmittance(height,distance,u.haze_density,max(u.fog_height,ATM_FLOAT(1.0))); return color*tr+u.haze_color*(ATM_FLOAT(1.0)-tr); }

ATM_INLINE float atm_hash3(vec3 p) { const float q=sin(dot(p,vec3(ATM_FLOAT(127.1),ATM_FLOAT(311.7),ATM_FLOAT(74.7))))*ATM_FLOAT(43758.5453); return fract(q); }
ATM_INLINE float atm_value_noise3(vec3 p) {
    const vec3 b=vec3(floor(p.x),floor(p.y),floor(p.z)); const vec3 f=vec3(fract(p.x),fract(p.y),fract(p.z)); const vec3 s=vec3(f*f*(vec3(ATM_FLOAT(3.0))-f*ATM_FLOAT(2.0)));
    const float a=atm_hash3(b); const float c=atm_hash3(b+vec3(ATM_FLOAT(1.0),ATM_FLOAT(0.0),ATM_FLOAT(0.0))); const float d=atm_hash3(b+vec3(ATM_FLOAT(0.0),ATM_FLOAT(1.0),ATM_FLOAT(0.0))); const float e=atm_hash3(b+vec3(ATM_FLOAT(1.0),ATM_FLOAT(1.0),ATM_FLOAT(0.0))); const float f0=atm_hash3(b+vec3(ATM_FLOAT(0.0),ATM_FLOAT(0.0),ATM_FLOAT(1.0))); const float f1=atm_hash3(b+vec3(ATM_FLOAT(1.0),ATM_FLOAT(0.0),ATM_FLOAT(1.0))); const float f2=atm_hash3(b+vec3(ATM_FLOAT(0.0),ATM_FLOAT(1.0),ATM_FLOAT(1.0))); const float f3=atm_hash3(b+vec3(ATM_FLOAT(1.0),ATM_FLOAT(1.0),ATM_FLOAT(1.0)));
    const float x0=mix(a,c,s.x); const float x1=mix(d,e,s.x); const float x2=mix(f0,f1,s.x); const float x3=mix(f2,f3,s.x); return clamp(mix(mix(x0,x1,s.y),mix(x2,x3,s.y),s.z),ATM_FLOAT(0.0),ATM_FLOAT(1.0));
}
ATM_INLINE float atm_tile_noise3(vec3 p,float period) { const vec3 q=vec3(p.x-floor(p.x/period)*period,p.y-floor(p.y/period)*period,p.z-floor(p.z/period)*period); return atm_value_noise3(q); }
ATM_INLINE float atm_perlin_worley(vec3 p,float period) { float value=ATM_FLOAT(0.0); float amp=ATM_FLOAT(0.5); float frequency=ATM_FLOAT(1.0); for(int i=0;i<4;i++){value+=amp*atm_tile_noise3(p*frequency,period*frequency); frequency*=ATM_FLOAT(2.0); amp*=ATM_FLOAT(0.5);} return clamp(value,ATM_FLOAT(0.0),ATM_FLOAT(1.0)); }
ATM_INLINE float atm_worley_like(vec3 p,float period) { const float cell=period; const vec3 wrapped=vec3(p.x-floor(p.x/period)*period,p.y-floor(p.y/period)*period,p.z-floor(p.z/period)*period); const vec3 base=vec3(floor(wrapped.x/cell),floor(wrapped.y/cell),floor(wrapped.z/cell)); p=wrapped; float nearest=ATM_FLOAT(1.0); for(int iz=-1;iz<=1;iz++){for(int iy=-1;iy<=1;iy++){for(int ix=-1;ix<=1;ix++){const vec3 c=base+vec3(float(ix),float(iy),float(iz)); const vec3 feature=c+vec3(atm_hash3(c+vec3(ATM_FLOAT(1.0),ATM_FLOAT(0.0),ATM_FLOAT(0.0))),atm_hash3(c+vec3(ATM_FLOAT(0.0),ATM_FLOAT(2.0),ATM_FLOAT(0.0))),atm_hash3(c+vec3(ATM_FLOAT(0.0),ATM_FLOAT(0.0),ATM_FLOAT(3.0)))); const vec3 d=(p-feature*cell)/cell; nearest=min(nearest,dot(d,d));}}} return clamp(ATM_FLOAT(1.0)-atm_safe_sqrt(nearest),ATM_FLOAT(0.0),ATM_FLOAT(1.0)); }
ATM_INLINE float atm_height_gradient(float height,float type_value) { const float cumulus=smoothstep(ATM_FLOAT(0.0),ATM_FLOAT(0.18),height)*(ATM_FLOAT(1.0)-smoothstep(ATM_FLOAT(0.58),ATM_FLOAT(1.0),height)); const float stratus=smoothstep(ATM_FLOAT(0.10),ATM_FLOAT(0.32),height)*(ATM_FLOAT(1.0)-smoothstep(ATM_FLOAT(0.56),ATM_FLOAT(0.82),height)); const float storm=smoothstep(ATM_FLOAT(0.0),ATM_FLOAT(0.10),height)*(ATM_FLOAT(1.0)-smoothstep(ATM_FLOAT(0.35),ATM_FLOAT(1.0),height)); return clamp(mix(mix(cumulus,stratus,clamp(type_value,ATM_FLOAT(0.0),ATM_FLOAT(1.0))),storm,clamp(type_value-ATM_FLOAT(0.66),ATM_FLOAT(0.0),ATM_FLOAT(1.0))),ATM_FLOAT(0.0),ATM_FLOAT(1.0)); }
ATM_INLINE float atm_cloud_density_from_shape(vec3 position,CloudWeather weather,float shape_noise) { const float h=clamp(position.z,ATM_FLOAT(0.0),ATM_FLOAT(1.0)); const float shape=atm_height_gradient(h,weather.type_value); const float threshold=clamp(weather.coverage,ATM_FLOAT(0.0),ATM_FLOAT(1.0)); const float d=smoothstep(threshold-ATM_FLOAT(0.18),threshold+ATM_FLOAT(0.16),shape_noise)*shape; return clamp(d*(ATM_FLOAT(0.72)+ATM_FLOAT(0.28)*shape_noise),ATM_FLOAT(0.0),ATM_FLOAT(1.0)); }
ATM_INLINE float atm_cloud_density(vec3 position,CloudWeather weather) { const float base=atm_perlin_worley(position*ATM_FLOAT(4.0),ATM_FLOAT(128.0)); const float detail=atm_worley_like(position*ATM_FLOAT(32.0),ATM_FLOAT(1.0)); return atm_cloud_density_from_shape(position,weather,ATM_FLOAT(0.65)*base+ATM_FLOAT(0.35)*detail); }
ATM_INLINE float atm_beer_powder(float optical_depth,float powder) { const float t=exp(-max(optical_depth,ATM_FLOAT(0.0))); return (ATM_FLOAT(1.0)-t)*(ATM_FLOAT(1.0)+powder*(ATM_FLOAT(1.0)-t)); }
ATM_INLINE float atm_cloud_light_transmittance(vec3 position,vec3 sun_direction,CloudWeather weather) { float od=ATM_FLOAT(0.0); const int light_steps=8; for(int i=1;i<=light_steps;i++){const float distance=float(i)*ATM_FLOAT(0.08); od+=atm_cloud_density(position+sun_direction*distance,weather)*ATM_FLOAT(0.16);} return exp(-od); }
ATM_INLINE vec3 atm_cloud_radiance(vec3 position,vec3 view_direction,vec3 sun_direction,CloudWeather weather,vec3 ambient) { const float density=atm_cloud_density(position,weather); const float light=atm_cloud_light_transmittance(position,sun_direction,weather); const float phase=atm_dual_lobe_phase(dot(view_direction,sun_direction)); const float powder=atm_beer_powder(density*ATM_FLOAT(1.4),ATM_FLOAT(0.7)); return ambient*(density*(ATM_FLOAT(1.0)-light))+vec3(light*phase*powder*density); }

#endif
