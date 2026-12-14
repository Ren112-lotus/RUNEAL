#version 460
#include "frame.glsl"
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;

vec3 tone(vec3 x) {
    x=max(x,vec3(0.0));
    vec3 film=(x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14);
    return clamp(film,0.0,1.0);
}
vec3 fetch(vec2 p) {
    return textureLod(postColor,p,0).rgb;
}
vec3 antialias() {
    vec2 px=1.0/frame.screen.xy;
    if(frame.screen.x>frame.screen.z*1.25) {
        vec2 d=vec2(0.25)/frame.screen.zw;
        return 0.25*(fetch(uv+d)+fetch(uv-d)+fetch(uv+vec2(d.x,-d.y))+fetch(uv-vec2(d.x,-d.y)));
    }
    vec3 c=fetch(uv);
    if(frame.temporal.x>0.0) {
        vec2 dx=vec2(px.x,0),dy=vec2(0,px.y);
        vec3 avg=0.25*(fetch(uv-dx)+fetch(uv+dx)+fetch(uv-dy)+fetch(uv+dy));
        return max(vec3(0),c+clamp(c-avg,-0.22*c,0.22*c)*0.37);
    }
    // Edge-directed filter. Evaluate contrast after a soft luminance compression.
    vec4 l=vec4(luminance(fetch(uv+vec2(-px.x,-px.y))),
                luminance(fetch(uv+vec2( px.x,-px.y))),
                luminance(fetch(uv+vec2(-px.x, px.y))),
                luminance(fetch(uv+vec2( px.x, px.y))));
    l=sqrt(max(vec4(0),l/(1.0+l)));
    float lo=min(min(l.x,l.y),min(l.z,l.w));
    float hi=max(max(l.x,l.y),max(l.z,l.w));
    if(hi-lo<max(0.031,hi*0.11)) return c;
    vec2 dir=vec2(l.z+l.w-l.x-l.y,l.x+l.z-l.y-l.w);
    float reduce=max(0.006,dot(l,vec4(0.03)));
    dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+reduce),vec2(-6),vec2(6))*px;
    vec3 a=0.5*(fetch(uv-dir/6.0)+fetch(uv+dir/6.0));
    vec3 b=0.5*a+0.25*(fetch(uv-dir*0.5)+fetch(uv+dir*0.5));
    float v=luminance(b);
    float lb=sqrt(v/(1.0+v));
    return mix(c,(lb<lo || lb>hi) ? a : b,0.78);
}
vec3 haze(float level) {
    vec2 d=0.55*exp2(level)/frame.screen.xy;
    return 0.25*(textureLod(glowMap,uv+d,level).rgb+textureLod(glowMap,uv-d,level).rgb+
        textureLod(glowMap,uv+vec2(d.x,-d.y),level).rgb+textureLod(glowMap,uv+vec2(-d.x,d.y),level).rgb);
}
void main() {
    vec3 color=antialias();
    if(frame.lens.y>0.0) {
        float lod=log2(max(0.25,frame.screen.y/840.0));
        vec3 bloom=0.26*haze(lod+1.0)+0.27*haze(lod+2.2)+0.26*haze(lod+3.55)+0.21*haze(lod+5.1);
        color+=bloom*frame.lens.y;
    }
    vec2 centered=uv*2-1;
    float vignette=1.0-frame.lens.w*smoothstep(0.15,1.95,dot(centered,centered));
    color=tone(color*frame.lens.x*vignette);
    color=mix(vec3(luminance(color)),color,frame.lens.z);
    color=clamp((color-0.18)*frame.options.y+0.18,0.0,1.0);
    color=gammaEncode(color)+(hash12(gl_FragCoord.xy)-0.5)/255.0;
    if(frame.options.z>0.5) color=linearize(max(vec3(0),color));
    outColor=vec4(color,1);
}
