#ifndef RUNEAL_FRAME
#define RUNEAL_FRAME

struct PointLight {
    vec4 positionRadius;
    vec4 colorPower;
};

layout(std140,set=0,binding=0) uniform Frame {
    mat4 vp[2];
    mat4 inverseVP[2];
    mat4 shadow[2];
    vec4 eye[2];
    vec4 sun;        // direction to the sun, seconds
    vec4 sunlight;   // direct irradiance, angular radius
    vec4 ambient;    // indirect irradiance, night
    vec4 zenith;     // sky colour, cloud coverage
    vec4 horizon;    // sky colour, wind speed
    vec4 fog;        // inscattering, air density
    vec4 atmosphere; // falloff height, shafts, near, far
    vec4 water;      // height, waves, clarity, enabled
    vec4 shallow;    // colour, foam
    vec4 deep;
    vec4 lens;       // exposure, bloom, saturation, vignette
    vec4 screen;     // internal resolution, output resolution
    vec4 options;    // quality, contrast, sRGB attachment, light count
    vec4 shadowInfo; // cascade radii, map resolution, aurora
    PointLight lights[24];
    mat4 previousVP;
    vec4 temporal; // history weight, jitter index, TAA enabled, delta seconds
    vec4 panorama; // yaw cosine and sine, intensity, last GGX mip or -1
    vec4 diffuseSH[9];
    vec4 tileScale;
    uvec4 lightsByTile[432];
} frame;
uint lightMask(vec2 pixel,uint pass) {
    vec2 scale=pass==1u?frame.tileScale.zw:frame.tileScale.xy;
    uvec2 tile=min(uvec2(pixel*scale),uvec2(31u,17u));
    uint index=pass*144u+tile.y*8u+(tile.x>>2u);
    return frame.lightsByTile[index][tile.x&3u];
}
layout(push_constant) uniform Draw {
    uint view;
    uint material;
    uint jointBase;
    int weightBias;
    uint atlas;
    float pixelU;
    float pixelV;
    uint meanWind;
} draw;

// Restore fractional coverage of fine leaves in the lower mip levels.
// Each slab receives a different phase. The 64-texel period is shared
// by the snapped sunlight grid, so shifting it doesn't shuffle the mask.
float cutoffFor(float cutoff,vec2 tex,vec2 pixel) {
    if(draw.atlas==0u) return cutoff;
    vec2 cell=floor(tex/(float(draw.atlas)*vec2(draw.pixelU,draw.pixelV)));
    float seed=dot(cell,vec2(0.32133,0.754878));
    float position=dot(mod(floor(pixel),64.0),vec2(0.06711056,0.00583715));
    float noise=fract(52.9829189*fract(position+seed));
    return mix(cutoff,noise,0.83);
}
struct Instance { mat4 model; vec4 tint; };
layout(std430,set=0,binding=16) readonly buffer MovingInstances { Instance moving[]; };
layout(std430,set=0,binding=1) readonly buffer Instances { Instance instances[]; };
Instance loadInstance(uint id) {
    if((id&0x80000000u)!=0u) return moving[id&0x7fffffffu];
    return instances[id];
}
struct Material {
    vec4 albedo;
    vec4 emission;   // linear colour, alpha cutoff
    vec4 params;     // roughness, metallic, normal scale, surface
    vec4 extra;      // scale, indirect, normal map, texture bits
    vec4 flags;      // occlusion strength, blended
};
layout(std430,set=0,binding=2) readonly buffer Materials { Material materials[]; };
layout(set=0,binding=3) uniform sampler2D randomMap;
layout(set=0,binding=4) uniform sampler2DShadow nearShadow;
layout(set=0,binding=5) uniform sampler2DShadow farShadow;
layout(set=0,binding=6) uniform sampler2D reflected;
layout(set=0,binding=7) uniform sampler2D opaque;
layout(set=0,binding=8) uniform sampler2D depthMap;
layout(set=0,binding=9) uniform sampler2D resolved;
layout(set=0,binding=10) uniform sampler2D glowMap;

struct Influence { uvec4 joints; vec4 weights; };
layout(std430,set=0,binding=11) readonly buffer Weights { Influence weights[]; };
layout(std430,set=0,binding=12) readonly buffer Joints { mat4 pose[]; };

layout(set=0,binding=13) uniform sampler2D historyMap;
layout(set=0,binding=14) uniform sampler2D postColor;
layout(set=0,binding=15) uniform sampler2D radianceMap;
layout(set=1,binding=0) uniform sampler2D albedoMap;
layout(set=1,binding=1) uniform sampler2D normalMap;
layout(set=1,binding=2) uniform sampler2D metalRoughMap;
layout(set=1,binding=3) uniform sampler2D emissionMap;
layout(set=1,binding=4) uniform sampler2D occlusionMap;

const float PI=3.14159265359;
vec3 panoramaDirection(vec3 d) {
    vec2 rot=frame.panorama.xy;
    return vec3(rot.x*d.x-rot.y*d.z,d.y,rot.y*d.x+rot.x*d.z);
}
vec3 radiance(vec3 worldDirection,float roughness) {
    vec3 d=panoramaDirection(worldDirection);
    float u=dot(d.xz,d.xz)<1e-12 ? 0.5 : atan(d.x,-d.z)/(2.0*PI)+0.5;
    vec2 uv=vec2(u,acos(clamp(d.y,-1.0,1.0))/PI);
    return frame.panorama.z*textureLod(radianceMap,uv,roughness*frame.panorama.w).rgb;
}
float square(float x) { return x*x; }
float sat(float x) { return clamp(x,0.0,1.0); }
float luminance(vec3 c) { return dot(c,vec3(0.2126,0.7152,0.0722)); }
float pow5(float x) { return x*x*x*x*x; }
vec3 linearize(vec3 c) {
    return mix(pow((c+0.055)/1.055,vec3(2.4)),c/12.92,lessThan(c,vec3(0.04045)));
}
vec3 gammaEncode(vec3 c) {
    return mix(1.055*pow(max(c,vec3(0)),vec3(1.0/2.4))-0.055,12.92*c,lessThan(c,vec3(0.0031308)));
}
vec3 worldPosition(vec2 uv,float depth,uint view) {
    vec4 w=frame.inverseVP[view]*vec4(uv*2.0-1.0,depth,1);
    return w.xyz/w.w;
}
vec3 ray(vec2 uv,uint view) {
    return normalize(worldPosition(uv,0.001,view)-frame.eye[view].xyz);
}
float hash12(vec2 p) {
    vec3 p3=fract(p.xyx*0.1031);
    p3+=dot(p3,p3.yzx+33.33);
    return fract((p3.x+p3.y)*p3.z);
}
vec4 rand4(vec2 p) {
    vec2 f=fract(p);
    vec2 uv=floor(p)+f*f*(3.0-2.0*f)+0.5;
    return textureLod(randomMap,uv/256.0,0);
}
float noise2(vec2 p) { return rand4(p).r; }
// The green channel is the next Z slice of red, offset by (37,17).
float noise3(vec3 p) {
    vec3 f=fract(p);
    f=f*f*(3.0-2.0*f);
    vec3 q=floor(p);
    vec2 v=textureLod(randomMap,(q.xy+q.z*vec2(37,17)+f.xy+0.5)/256.0,0).rg;
    return mix(v.r,v.g,f.z);
}
float fbm(vec2 p) {
    mat2 m=mat2(1.63,1.21,-1.21,1.63);
    float v=noise2(p)*0.54;
    p=m*p+7.3; v+=noise2(p)*0.26;
    p=m*p-3.1; v+=noise2(p)*0.13;
    p=m*p+1.2; v+=noise2(p)*0.07;
    return v;
}
#endif
