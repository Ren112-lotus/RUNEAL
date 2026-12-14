#ifndef RUNEAL_LIGHT
#define RUNEAL_LIGHT
#include "frame.glsl"

float pcf(sampler2DShadow map,vec3 q) {
    if(frame.options.x<0.5) return texture(map,q);
    vec2 d=vec2(0.58,0.92)/frame.shadowInfo.z;
    return 0.25*(texture(map,q+vec3(d,0))+texture(map,q-vec3(d,0))+
                 texture(map,q+vec3(d.y,-d.x,0))+texture(map,q-vec3(d.y,-d.x,0)));
}
vec3 shadowCoord(vec3 pos,uint layer) {
    vec3 q=(frame.shadow[layer]*vec4(pos,1)).xyz;
    return vec3(q.xy*0.5+0.5,q.z-0.000025);
}
float outerEdge(vec3 q) {
    return max(max(abs(q.x-0.5),abs(q.y-0.5)),abs(q.z-0.5));
}
float visibility(vec3 world,vec3 normal) {
    vec3 offset=normal*(1.35/frame.shadowInfo.z);
    vec3 q=shadowCoord(world+offset*frame.shadowInfo.x,0u);
    float edge=outerEdge(q);
    if(edge<0.43) return pcf(nearShadow,q);
    vec3 w=shadowCoord(world+offset*frame.shadowInfo.y,1u);
    float s=1.0;
    if(outerEdge(w)<0.5)
        s=mix(pcf(farShadow,w),1.0,smoothstep(0.435,0.5,outerEdge(w)));
    if(edge<0.5) s=mix(pcf(nearShadow,q),s,smoothstep(0.43,0.5,edge));
    return s;
}
float cloudShade(vec3 p) {
    vec2 q=p.xz*0.0035+frame.sun.xz*(250.0-p.y)*0.0035/max(frame.sun.y,0.3);
    q-=frame.sun.w*frame.horizon.w*vec2(0.012,0.004);
    return 1.0-0.44*smoothstep(0.45,0.85,noise2(q)+frame.zenith.a-0.57)
              *smoothstep(0.02,0.42,frame.zenith.a);
}
vec3 air(vec3 c,vec3 origin,vec3 world) {
    vec3 d=world-origin;
    float distance=length(d);
    float y0=max(0.0,origin.y-frame.water.x)/frame.atmosphere.x;
    float y1=max(0.0,world.y-frame.water.x)/frame.atmosphere.x;
    float height=abs(y1-y0)<0.01?exp(-y0):(exp(-y0)-exp(-y1))/(y1-y0);
    float localDensity=mix(0.13,1.0,smoothstep(16.0,144.0,distance));
    float mist=1.0-exp(-distance*frame.fog.w*(0.18+0.82*height)*localDensity);
    float sun=max(0.0,dot(d/max(distance,0.001),frame.sun.xyz));
    vec3 scattering=frame.fog.rgb+frame.sunlight.rgb*(0.052*pow(sun,6.0)+0.13*pow(sun,38.0));
    return mix(c,scattering,mist);
}
#endif
