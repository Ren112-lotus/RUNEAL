#extension GL_EXT_ray_query : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require

#include "trace_math.glsl"

struct Lamp {vec4 positionRadius; vec4 colorPower;};
struct Vertex {vec3 position;vec3 normal;vec2 uv;vec4 color;vec2 detail;};
layout(buffer_reference,scalar,buffer_reference_align=8) readonly buffer Vertices {Vertex v[];};
layout(buffer_reference,scalar,buffer_reference_align=4) readonly buffer Indices {uint v[];};
struct Object {
    Vertices vertices;
    Indices indices;
    uint material,flags;
    float area,pad;
    vec4 tint;
};
struct RayMaterial {
    vec4 base,emission,params,surface;
    uvec4 maps,extra;
    vec4 optics,extinction;
};
struct Pixel { vec4 color,albedo,normal; };
layout(set=0,binding=0) uniform accelerationStructureEXT world;
layout(std140,set=0,binding=1) uniform TraceFrame {
    vec4 eye,forward,right,up;
    vec4 sun,sunlight,ambient,zenith,horizon,fog,mist,aerial;
    vec4 water,shallow,deep,panorama,lens;
    uvec4 screen,settings;
    Lamp lights[128];
} frame;
layout(std430,set=0,binding=2) readonly buffer Objects { Object objects[]; };
layout(std430,set=0,binding=3) readonly buffer RayMaterials { RayMaterial materials[]; };
layout(std430,set=0,binding=4) buffer Image { Pixel imageOut[]; };
layout(set=0,binding=5) uniform sampler2D skyMap;
layout(set=0,binding=6) uniform sampler2DArray surfaceWaves;
layout(set=0,binding=7) uniform sampler2DArray refractedSun;
layout(set=0,binding=8) uniform sampler2D maps[];
layout(push_constant) uniform Tile {
    uvec2 origin,extent;
    uint start,count,pad0,pad1;
} tile;

vec4 texel(uint id,vec2 uv,float footprint) {
    float size=float(textureSize(maps[nonuniformEXT(id)],0).x);
    float lod=log2(max(1.0,footprint*size));
    return textureLod(maps[nonuniformEXT(id)],uv,lod);
}
vec4 sampleBand(vec2 uv,uint band,float level) {
    return textureLod(surfaceWaves,vec3(uv,float(band)),level);
}
float sunlightFlux(vec2 uv,uint plane) {
    return textureLod(refractedSun,vec3(uv,float(plane)),0.0).r;
}
#include "trace_hit.glsl"
vec4 fetchSky(vec3 direction) {
    vec2 uv=vec2(atan(direction.x,-direction.z)/TAU+0.5,acos(clamp(direction.y,-1.0,1.0))/PI);
    return textureLod(skyMap,uv,0);
}
bool trace(vec3 origin,vec3 dir,float from,float to,uint mask,bool shadow,float cone,out Hit hit) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q,world,shadow?gl_RayFlagsTerminateOnFirstHitEXT:gl_RayFlagsNoneEXT,
                          mask,origin,from,dir,to);
    while(rayQueryProceedEXT(q)) {
        if(rayQueryGetIntersectionTypeEXT(q,false)!=gl_RayQueryCandidateIntersectionTriangleEXT) continue;
        Object instance=objects[rayQueryGetIntersectionInstanceCustomIndexEXT(q,false)];
        RayMaterial m=materials[instance.material];
        uint index=3*rayQueryGetIntersectionPrimitiveIndexEXT(q,false);
        vec3 w=bary(rayQueryGetIntersectionBarycentricsEXT(q,false));
        Vertex a=instance.vertices.v[instance.indices.v[index]];
        Vertex b=instance.vertices.v[instance.indices.v[index+1]];
        Vertex c=instance.vertices.v[instance.indices.v[index+2]];
        if(acceptHit(a,b,c,m,instance.tint,w,shadow)) rayQueryConfirmIntersectionEXT(q);
    }
    if(rayQueryGetIntersectionTypeEXT(q,true)==gl_RayQueryCommittedIntersectionNoneEXT) return false;
    if(shadow) return true;
    float t=rayQueryGetIntersectionTEXT(q,true);
    Object instance=objects[rayQueryGetIntersectionInstanceCustomIndexEXT(q,true)];
    RayMaterial m=materials[instance.material];
    uint index=3*rayQueryGetIntersectionPrimitiveIndexEXT(q,true);
    Vertex a=instance.vertices.v[instance.indices.v[index]];
    Vertex b=instance.vertices.v[instance.indices.v[index+1]];
    Vertex c=instance.vertices.v[instance.indices.v[index+2]];
    vec3 w=bary(rayQueryGetIntersectionBarycentricsEXT(q,true));
    mat3 transform=mat3(rayQueryGetIntersectionObjectToWorldEXT(q,true));
    mat3 normalMatrix=transpose(mat3(rayQueryGetIntersectionWorldToObjectEXT(q,true)));
    shadeHit(a,b,c,m,instance.tint,w,transform,normalMatrix,origin,dir,t,cone,hit);
    return true;
}
bool blocked(vec3 p,vec3 dir,float distance) {
    shadowTint=vec3(1);
    Hit dummy;
    return trace(p,dir,0.0001,distance,SHADOW,true,0.0,dummy);
}
