#include "trace_noise.glsl"
#include "material_detail.glsl"
void surfaceDetail(MUTABLE(Hit) h,vec2 uv,vec3 dir,float footprint,vec3 du,vec3 dv) {
    if((h.type>=ROCK && h.type<=TILE) || h.type==BARK || (h.type>=BRONZE && h.type<=MOSS))
        relief(h.type,h.p,uv,du,dv,footprint,h.base,h.normal,h.rough,h.metal);
    if(h.type==UNLIT) h.emission+=h.base;
    if(h.type==PAPER) lanternPaper(h.p,uv,abs(dot(dir,h.normal)),footprint,h.base,h.emission);
}
