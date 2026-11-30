#version 450
#extension GL_GOOGLE_include_directive : enable
#include "../include/atmosphere_shared.h"
layout(location=0) out vec4 out_color;
layout(location=0) in vec2 uv;
layout(binding=0,set=0) uniform sampler2D sky_view_lut;
layout(binding=1,set=0) uniform sampler3D base_noise;
layout(binding=2,set=0) uniform sampler3D detail_noise;
layout(binding=3,set=0) uniform CloudBlock { vec4 sun; vec4 weather; vec4 camera; vec4 temporal; } cloud_block;
layout(binding=4,set=0) uniform sampler2D weather_map;
float blue_noise(vec2 p){ return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453); }
void main(){ CloudWeather weather; weather.coverage=cloud_block.weather.x; weather.type_value=cloud_block.weather.y; weather.precipitation=cloud_block.weather.z; weather.storm=cloud_block.weather.w; vec3 view_dir=normalize(vec3(uv*2.0-1.0,1.0)); vec3 sun_dir=normalize(cloud_block.sun.xyz); float jitter=blue_noise(gl_FragCoord.xy)*0.07+cloud_block.temporal.x; vec3 ambient=texture(sky_view_lut,uv).rgb; vec3 accum=vec3(0.0); float trans=1.0; for(int i=0;i<32;i++){ float t=(float(i)+jitter)/32.0; vec3 q=vec3(view_dir.xy*0.4+t*0.08,clamp(t,0.0,1.0)); vec4 weather_sample=texture(weather_map,q.xy); CloudWeather local_weather=weather; local_weather.coverage=clamp(mix(weather.coverage,weather_sample.r,weather_sample.a),0.0,1.0); local_weather.type_value=clamp(mix(weather.type_value,weather_sample.g,weather_sample.a),0.0,1.0); float shape_noise=0.65*texture(base_noise,q).r+0.35*texture(detail_noise,q*4.0).r; float density=atm_cloud_density_from_shape(q,local_weather,shape_noise); float light_od=0.0; for(int j=1;j<=6;j++){ vec3 lq=q+sun_dir*(float(j)*0.10); float ln=0.65*texture(base_noise,lq).r+0.35*texture(detail_noise,lq*4.0).r; light_od+=atm_cloud_density_from_shape(lq,local_weather,ln)*0.10; } float light=exp(-light_od); float phase=atm_dual_lobe_phase(dot(view_dir,sun_dir)); float powder=atm_beer_powder(density*1.4,0.7); vec3 sample=ambient*(density*(1.0-light))+vec3(light*phase*powder*density); float alpha=1.0-exp(-density*0.15); accum+=trans*sample*alpha; trans*=1.0-alpha; if(trans<0.01)break; } out_color=vec4(accum,1.0-trans); }
