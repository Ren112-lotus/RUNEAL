#version 460
#include "light.glsl"
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;

vec3 atPixel(vec2 p) {
    return worldPosition(p,textureLod(depthMap,p,0).r,0u);
}
vec3 derivative(vec3 p,vec2 stepUV) {
    vec3 a=atPixel(uv+stepUV)-p;
    vec3 b=p-atPixel(uv-stepUV);
    return dot(a,a)<dot(b,b)?a:b;
}
float occlusion(vec3 p,float distance) {
    if(frame.options.x<0.5 || distance>125.0) return 1.0;
    vec2 pixel=1.0/frame.screen.xy;
    vec3 dx=derivative(p,vec2(pixel.x,0)),dy=derivative(p,vec2(0,pixel.y));
    vec3 N=cross(dy,dx);
    N*=inversesqrt(max(dot(N,N),1e-18));
    float radius=clamp(distance*0.043,0.32,1.95);
    float projected=clamp(radius*frame.screen.y/distance,5.0,64.0);
    int taps=frame.options.x>2.5?20:frame.options.x>1.5?12:7;
    float angle=hash12(floor(gl_FragCoord.xy))*2.399963;
    vec2 d=vec2(cos(angle),sin(angle));
    float amount=0.0;
    for(int i=0;i<taps;i++) {
        d=mat2(-0.73737,0.67549,-0.67549,-0.73737)*d;
        vec2 delta=round(d*(1.0+projected*square((float(i)+1.0)/float(taps))))*pixel;
        vec3 v=atPixel(uv+delta)-p;
        float r=length(v);
        amount+=max(0.0,dot(N,v)/max(r,0.00001)-0.095)*(1.0-smoothstep(0.05,1.0,r/radius));
    }
    return 1.0-min(0.56,amount*1.56/float(taps))*(1.0-smoothstep(55.0,125.0,distance));
}

vec2 ripples(vec2 p,float t,float distance) {
    vec2 flow=vec2(t,-t*0.67);
    vec2 n=(rand4(p*vec2(0.63,2.5)+flow*0.46).ba-0.5)*0.55;
    n+=(rand4(p*vec2(2.4,7.6)-flow*0.84+n).rg-0.5)*0.47;
    float fade=1.0-smoothstep(20.0,110.0,distance);
    n+=(rand4(p*vec2(7.7,23.5)+flow*1.2).ab-0.5)*0.32*fade;
    n.y+=0.18*sin(dot(p,vec2(0.94,6.25))-t*1.85+n.x*1.6);
    n.x+=0.13*sin(dot(p,vec2(0.77,-3.92))-t+n.y*1.6);
    return n*frame.water.y;
}
vec3 lake(vec3 eye,vec3 rd,vec3 p,float distance,float bottomDistance) {
    float t=frame.sun.w*max(0.05,frame.horizon.w);
    float path=max(0.0,bottomDistance-distance);
    float depth=-rd.y*path;
    vec2 waves=ripples(p.xz,t,distance);
    vec3 N=normalize(vec3(waves.x*0.18,1,waves.y*0.24));
    float ndv=sat(dot(N,-rd));
    float fresnel=0.023+0.92*pow5(1.0-ndv);
    float light=visibility(p,vec3(0,1,0))*cloudShade(p);
    float attenuation=1.0-exp(-path/frame.water.z);
    vec2 offset=waves*vec2(0.015,0.032)*smoothstep(0.0,0.56,depth);
    vec2 through=uv-offset*0.45;
    vec3 bottom=atPixel(through);
    if(bottom.y>frame.water.x || length(bottom-eye)<distance) {
        through=uv;
        bottom=atPixel(uv);
    }
    vec3 refracted=textureLod(opaque,through,0).rgb;
    vec2 causticCoord=bottom.xz*1.38+t*vec2(0.16,-0.08);
    float caustics=abs(noise2(causticCoord)-noise2(causticCoord*1.51+waves*0.38));
    refracted*=1.0+0.75*exp(-caustics*23.0)*light*smoothstep(0.0,0.25,depth);
    vec3 waterColor=mix(frame.shallow.rgb,frame.deep.rgb,1.0-exp(-0.46*depth/frame.water.z));
    waterColor*=frame.ambient.rgb*0.72+frame.sunlight.rgb*(0.16*light+0.014);
    vec3 transmission=mix(refracted*exp(-vec3(0.36,0.085,0.045)*path),waterColor,attenuation);
    vec3 R=reflect(rd,N);
    vec2 reflectionUV=uv+offset*vec2(1.0,1.4);
    vec3 reflection=textureLod(reflected,reflectionUV,0).rgb;
    reflection=mix(reflection,frame.horizon.rgb,0.035);
    vec3 color=mix(transmission,reflection,0.18+0.82*fresnel);
    float sun=sat(dot(R,frame.sun.xyz));
    float sparkle=pow(sun,460.0)*0.76+pow(sun,2200.0)*3.5;
    color+=frame.sunlight.rgb*light*(sparkle+0.045*pow(sun,24.0));

    uint litTiles=lightMask(gl_FragCoord.xy,2u);
    while(litTiles!=0u) {
        int i=findLSB(litTiles);
        litTiles&=litTiles-1u;
        PointLight l=frame.lights[i];
        vec3 delta=l.positionRadius.xyz-p;
        float d2=dot(delta,delta);
        if(d2>square(l.positionRadius.w*1.7)) continue;
        float shine=pow(sat(dot(R,normalize(delta))),135.0);
        color+=l.colorPower.rgb*l.colorPower.a*(0.004+shine*0.29)/(0.3+d2);
    }

    if(depth<1.1 && frame.shallow.a>0.0) {
        float f=noise2(p.xz*4.0+waves+t*0.11);
        float v=noise2(p.xz*1.43-0.17*t);
        float line=0.115+0.055*sin(p.x*2.1+p.z*2.35-t*1.86)+0.15*(v-0.5);
        float foam=(1.0-smoothstep(line-0.04,line+0.08,depth+0.19*(f-0.5)))*0.8;
        foam+=smoothstep(0.61,0.82,f)*(1.0-smoothstep(0.05,0.52,depth))*0.56;
        color=mix(color,(frame.ambient.rgb+frame.sunlight.rgb*0.19*light)*0.88,sat(foam*frame.shallow.a));
    }
    return mix(color,air(color,eye,p),0.68);
}

vec3 rays(vec3 eye,vec3 rd,float distance) {
    if(frame.atmosphere.y<=0.0 || frame.options.x<0.5) return vec3(0);
    float dotSun=sat(dot(rd,frame.sun.xyz));
    float phase=0.08+0.28*pow(dotSun,4.0)+1.35*pow(dotSun,15.0);
    float range=min(distance,frame.shadowInfo.y);
    float lit=0.0;
    int count=frame.options.x>2.5?22:10;
    float jitter=hash12(gl_FragCoord.xy);
    for(int i=0;i<count;i++) {
        vec3 p=eye+rd*(range*(float(i)+jitter)/float(count));
        vec3 q=shadowCoord(p,1u);
        float sampleLight=outerEdge(q)<0.498?textureLod(farShadow,q,0):1.0;
        lit+=sampleLight*exp(-max(p.y-frame.water.x,0.0)*0.041);
    }
    return frame.sunlight.rgb*frame.atmosphere.y*phase*(lit/float(count))*(1.0-exp(-range*0.023));
}
void main() {
    vec3 eye=frame.eye[0].xyz;
    float depth=textureLod(depthMap,uv,0).r;
    vec3 world=worldPosition(uv,depth,0u);
    float distance=length(world-eye);
    vec3 rd=(world-eye)/max(distance,0.00001);
    vec3 color=textureLod(opaque,uv,0).rgb;
    float waterDistance=(eye.y-frame.water.x)/max(-rd.y,1e-7);
    if(frame.water.w>0.5 && rd.y<0.0 && waterDistance>0.0 && waterDistance<distance) {
        vec3 p=eye+rd*waterDistance;
        color=lake(eye,rd,p,waterDistance,distance);
        distance=waterDistance;
    } else if(depth>0.0) {
        color*=occlusion(world,distance);
    }
    color+=rays(eye,rd,distance);
    outColor=vec4(min(color,vec3(65000)),1);
}
