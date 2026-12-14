#version 460
#include "frame.glsl"

layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;

// Reprojection in a luminance-compressed YCoCg space. Bound stale history
// to the local distribution, especially on wind-driven leaves and water.
vec3 encode(vec3 c) {
    c/=1.0+luminance(c);
    return vec3(dot(c,vec3(0.25,0.5,0.25)),(c.r-c.b)*0.5,(c.g*2.0-c.r-c.b)*0.25);
}
vec3 decode(vec3 q) {
    vec3 c=vec3(q.x+q.y-q.z,q.x+q.z,q.x-q.y-q.z);
    return max(c,vec3(0.0))/max(0.001,1.0-luminance(c));
}
void main() {
    float z=textureLod(depthMap,uv,0).r;
    vec3 world=worldPosition(uv,z,0u);
    bool water=frame.water.w>0.5 && frame.eye[0].y>frame.water.x && world.y<frame.water.x;
    if(water) {
        world=mix(frame.eye[0].xyz,world,(frame.eye[0].y-frame.water.x)/(frame.eye[0].y-world.y));
        vec4 clip=frame.vp[0]*vec4(world,1);
        z=clip.z/clip.w;
    }
    vec3 current=textureLod(resolved,uv,0).rgb;
    outColor=vec4(current,z);
    if(frame.temporal.x<=0.0) return;
    bool background=z==0.0;
    vec4 previous=frame.previousVP*(background?vec4(world-frame.eye[0].xyz,0.0):vec4(world,1.0));
    if(previous.w<=0.0) return;
    vec2 sampleUV=previous.xy/previous.w*0.5+0.5;
    if(any(lessThan(sampleUV,vec2(0))) || any(greaterThan(sampleUV,vec2(1)))) return;
    vec4 history=textureLod(historyMap,sampleUV,0);
    float expected=background?0.0:previous.z/previous.w;
    float depthDelta=abs(history.a-expected)/max(expected,0.0001);
    if(depthDelta>0.12) return;

    vec3 lo=vec3(1e4),hi=vec3(-1e4),sum=vec3(0),variance=vec3(0);
    for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++) {
        vec3 s=encode(textureLod(resolved,uv+vec2(x,y)/frame.screen.xy,0).rgb);
        sum+=s;
        variance+=s*s;
        lo=min(lo,s); hi=max(hi,s);
    }
    vec3 mean=sum/9.0;
    vec3 sigma=sqrt(max(vec3(0),variance/9.0-mean*mean));
    vec3 width=sigma*1.45+0.002;
    vec3 old=clamp(encode(history.rgb),max(lo,mean-width),min(hi,mean+width));
    float velocity=length((uv-sampleUV)*frame.screen.xy);
    float stability=mix(0.91,0.59,smoothstep(1.0,13.0,velocity));
    if(water) stability=min(stability,0.47);
    stability*=1.0-smoothstep(0.012,0.115,depthDelta);
    outColor.rgb=decode(mix(encode(current),old,min(frame.temporal.x,stability)));
}
