#include "frame.glsl"
layout(location=5) in uint instanceID;
// Place a stack of alpha-tested layers along the local axis nearest
// the current view. The shadow projection uses the sun as its eye.
vec3 projectLayers(mat4 model,vec3 position,vec3 extent,vec4 center,vec2 detail,
                   bool shadow,inout vec2 uv,out float wind) {
    vec3 pivot=center.xyz;
    vec3 ray=shadow?frame.sun.xyz:frame.eye[draw.view].xyz-(model*vec4(pivot,1)).xyz;
    vec3 dir=abs(inverse(mat3(model))*ray)/extent;
    vec3 p=(position-pivot)/extent;
    int axis=dir.x>dir.y?0:1;
    if(dir.z>dir[axis]) axis=2;
    // Two packed 24-bit integers hold this corner in each of the three
    // projection cells. Only the selected rectangle reaches rasterization.
    uvec2 packedCorner=uvec2(center.w,detail.x);
    vec2 pixel=vec2((packedCorner>>uint(axis*8))&255u);
    p.xy=2.0*(pixel-3.0)/(float(draw.atlas)-6.0)-1.0;
    uv=(uv+pixel+vec2(float(axis)*float(draw.atlas),0))*vec2(draw.pixelU,draw.pixelV);
    if(axis==0) p=p.zxy;
    if(axis==1) p=p.yzx;
    wind=detail.y*clamp(0.49+0.48*p.y,0.0,1.0);
    return pivot+extent*p;
}
mat4 transformVertex(mat4 model) {
    if(draw.jointBase==0xffffffffu) return model;
    Influence influence=weights[gl_VertexIndex+draw.weightBias];
    uvec4 j=influence.joints+draw.jointBase;
    vec4 w=influence.weights;
    return w.x*pose[j.x]+w.y*pose[j.y]+w.z*pose[j.z]+w.w*pose[j.w];
}
vec3 moveWind(vec3 p,float weight) {
    if(weight==0.0) return p;
    float sway=0.38;
    if(draw.meanWind==0u) {
        float t=frame.sun.w*1.7;
        float wave=sin(t+dot(p.xz,vec2(0.72,0.42)));
        float ripple=sin(t*2.13+p.z*2.8+p.x*1.1+p.y*0.31);
        sway=0.38+wave*0.52+ripple*0.21;
    }
    float bend=weight*frame.horizon.w*sway;
    return p+vec3(bend,-0.16*abs(bend),bend*0.42);
}
