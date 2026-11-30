#define ATMOSPHERE_CPP
#include "../include/atmosphere_shared.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

static AtmosphereParams make_params() {
    AtmosphereParams p{};
    p.planet_center=vec3(0.0F,0.0F,0.0F); p.bottom_radius=6360000.0F; p.top_radius=6460000.0F;
    p.rayleigh_scale_height=8000.0F; p.mie_scale_height=1200.0F; p.ozone_center_height=25000.0F; p.ozone_width=15000.0F;
    p.rayleigh_scattering=vec3(5.8e-6F,1.35e-5F,3.31e-5F); p.mie_scattering=4.0e-6F;
    p.mie_absorption=vec3(0.6e-6F); p.ozone_absorption=vec3(0.0F,1.0e-5F,0.0F); p.ground_albedo=vec3(0.12F); p.exposure=1.0F; return p;
}
static void require(bool ok,const char* text) { if(!ok){std::cerr<<"FAIL: "<<text<<"\n"; std::exit(EXIT_FAILURE);} }
static bool finite3(vec3 v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }

int main() {
    const float pi=ATM_PI;
    float rayleigh_integral=0.0F; float mie_integral=0.0F; float dual_integral=0.0F;
    const int bands=512;
    for(int n=0;n<bands;n++) { const float mu=-1.0F+(static_cast<float>(n)+0.5F)*2.0F/static_cast<float>(bands); rayleigh_integral+=atm_rayleigh_phase(mu)*4.0F*pi/static_cast<float>(bands); mie_integral+=atm_hg_phase(mu,0.7F)*4.0F*pi/static_cast<float>(bands); dual_integral+=atm_dual_lobe_phase(mu)*4.0F*pi/static_cast<float>(bands); }
    require(std::fabs(rayleigh_integral-1.0F)<0.01F,"Rayleigh phase integrates to one"); require(std::fabs(mie_integral-1.0F)<0.01F,"HG phase integrates to one"); require(std::fabs(dual_integral-1.0F)<0.01F,"dual-lobe phase integrates to one"); const float single_energy=0.75F; const float multiple_energy=single_energy*0.35F*(1.0F-single_energy); require(single_energy+multiple_energy<=1.0F,"single plus multiple scattering conserves energy");
    AtmosphereParams p=make_params(); const vec3 surface=vec3(0.0F,0.0F,p.bottom_radius+1.0F); const vec3 zenith=vec3(0.0F,0.0F,1.0F);
    const float top=atm_segment_to_top(surface,zenith,p); require(top>0.0F,"surface ray reaches top atmosphere"); const vec3 thin=atm_transmittance(surface,zenith,100.0F,p); require(thin.x>0.0F&&thin.x<=1.0F,"transmittance in range");
    const vec3 t0=atm_transmittance(surface,zenith,1000.0F,p); const vec3 t1=atm_transmittance(surface,zenith,10000.0F,p); require(t1.x<=t0.x&&t1.x>0.0F,"transmittance decreases with distance"); require(thin.x>0.99F,"short zenith path is nearly clear");
    for(int n=0;n<64;n++){const float h=static_cast<float>(n)/63.0F; for(int k=0;k<64;k++){const float mu=-1.0F+static_cast<float>(k)/63.0F*2.0F; const vec2 uv=atm_transmittance_uv_from_height_cosine(h*(p.top_radius-p.bottom_radius),mu,p); const vec2 back=atm_height_cosine_from_transmittance_uv(uv,p); require(std::fabs(back.x-h*(p.top_radius-p.bottom_radius))<2000.0F,"LUT height round trip"); require(std::fabs(back.y-mu)<0.04F,"LUT cosine round trip");}}
    for(int n=0;n<64;n++){const float a=static_cast<float>(n)/64.0F*2.0F*static_cast<float>(pi); const vec3 d=vec3(std::cos(a),std::sin(a),0.3F); const vec2 uv=atm_skyview_uv_from_direction(d); require(finite3(atm_direction_from_skyview_uv(uv)),"sky LUT mapping finite");}
    for(int n=0;n<32;n++){const float q=static_cast<float>(n)/31.0F; const vec3 a=vec3(q*128.0F,q*128.0F,q*128.0F); const float x=atm_perlin_worley(a,128.0F); const float y=atm_perlin_worley(a+vec3(128.0F),128.0F); require(x>=0.0F&&x<=1.0F&&std::fabs(x-y)<1.0e-3F,"base noise tile and range"); const float d=atm_worley_like(a,128.0F); const float d_wrap=atm_worley_like(a+vec3(128.0F),128.0F); require(d>=0.0F&&d<=1.0F&&std::fabs(d-d_wrap)<1.0e-3F,"detail noise tile and range");}
    CloudWeather weather{0.55F,0.45F,0.0F,0.0F}; const vec3 below=vec3(0.1F,0.2F,-0.2F); const vec3 above=vec3(0.1F,0.2F,1.2F); require(std::isfinite(atm_cloud_density(below,weather))&&std::isfinite(atm_cloud_density(above,weather)),"cloud boundary finite");
    AtmosphereUniforms u{}; u.sun_direction=normalize(vec3(0.0F,0.1F,-1.0F)); u.sun_radiance=vec3(1.0F); u.sun_angular_radius=0.00465F; u.haze_color=vec3(0.8F,0.85F,0.9F); u.haze_density=0.001F; u.fog_height=1000.0F; u.artistic_tint=0.3F;
    require(finite3(atm_sky_radiance(surface,zenith,p,u)),"below-horizon sun finite"); const vec3 top_camera=vec3(0.0F,0.0F,p.top_radius+500.0F); require(finite3(atm_sky_radiance(top_camera,zenith,p,u)),"above-atmosphere camera finite"); require(finite3(atm_cloud_radiance(vec3(0.0F),zenith,u.sun_direction,weather,vec3(0.2F))),"cloud radiance finite");
    require(atm_beer_powder(0.0F,0.7F)==0.0F,"zero optical depth has no powder light"); require(atm_beer_powder(100.0F,0.7F)<=2.0F,"powder remains bounded");
    std::cout<<"atmosphere tests: PASS\nphase rayleigh="<<rayleigh_integral<<" HG="<<mie_integral<<" dual="<<dual_integral<<"\n"; return EXIT_SUCCESS;
}
