#define ATMOSPHERE_CPP
#include "../include/atmosphere_shared.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

static AtmosphereParams parameters() { AtmosphereParams p{}; p.planet_center=vec3(0.0F); p.bottom_radius=6360000.0F; p.top_radius=6460000.0F; p.rayleigh_scale_height=8000.0F; p.mie_scale_height=1200.0F; p.ozone_center_height=25000.0F; p.ozone_width=15000.0F; p.rayleigh_scattering=vec3(5.8e-6F,1.35e-5F,3.31e-5F); p.mie_scattering=4.0e-6F; p.mie_absorption=vec3(0.6e-6F); p.ozone_absorption=vec3(0.0F,1.0e-5F,0.0F); p.ground_albedo=vec3(0.12F); p.exposure=1.0F; return p; }
static float encode(float value) { const float mapped=1.0F-std::exp(-std::max(value,0.0F)*2.2F); return std::pow(std::clamp(mapped,0.0F,1.0F),1.0F/2.2F); }
int main(int argc,char** argv) {
    if(argc!=3){std::cerr<<"usage: reference_renderer <sun-angle-degrees> <output.ppm>\n";return EXIT_FAILURE;} const float angle=std::strtof(argv[1],nullptr)*ATM_PI/180.0F; const std::string path(argv[2]); const int width=320; const int height=180; const AtmosphereParams p=parameters(); AtmosphereUniforms u{}; u.sun_direction=normalize(vec3(std::cos(angle),0.18F,std::sin(angle))); u.sun_radiance=vec3(18.0F,16.0F,13.0F); u.sun_angular_radius=0.00465F; u.artistic_tint=0.18F; u.haze_color=vec3(0.75F,0.82F,0.95F); u.haze_density=0.00025F; u.fog_height=1200.0F;
    std::ofstream output(path,std::ios::binary); if(!output){std::cerr<<"cannot open output\n";return EXIT_FAILURE;} output<<"P6\n"<<width<<" "<<height<<"\n255\n"; const vec3 camera=vec3(0.0F,0.0F,p.bottom_radius+2.0F);
    for(int row=0;row<height;row++){for(int col=0;col<width;col++){const float x=(static_cast<float>(col)+0.5F)/static_cast<float>(width)*2.0F-1.0F; const float z=1.0F-(static_cast<float>(row)+0.5F)/static_cast<float>(height)*2.0F; const float y=atm_safe_sqrt(1.0F-std::min(x*x+z*z,0.96F)); const vec3 dir=normalize(vec3(x,y,z)); vec3 color=atm_sky_radiance(camera,dir,p,u); color=atm_aerial_perspective(color,1500.0F,300.0F,u); const unsigned char red=static_cast<unsigned char>(std::clamp(encode(color.x)*255.0F,0.0F,255.0F)); const unsigned char green=static_cast<unsigned char>(std::clamp(encode(color.y)*255.0F,0.0F,255.0F)); const unsigned char blue=static_cast<unsigned char>(std::clamp(encode(color.z)*255.0F,0.0F,255.0F)); output.put(static_cast<char>(red));output.put(static_cast<char>(green));output.put(static_cast<char>(blue)); }} return output.good()?EXIT_SUCCESS:EXIT_FAILURE;
}
