#version 460
#include "frame.glsl"

layout(early_fragment_tests) in;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;

// A shallow curved cloud layer. World-space sampling keeps the shapes anchored
// as the camera turns. March from the base towards the illuminated cloud tops.
float field(vec3 p,float h,float coverage) {
    vec3 q=p*vec3(1.13,1.82,1.13);
    float shape=0.49*noise3(q)+0.26*noise3(q*2.26+5.1)
              +0.14*noise3(q*5.83-7.3)+0.075*noise3(q*13.8);
    if(frame.options.x>0.5) shape+=0.035*noise3(q*32.0);
    else shape+=0.0175;
    float profile=smoothstep(0.0,0.15,h)*(1.0-smoothstep(0.32,1.0,h));
    return (shape-0.762+coverage*0.46+profile*0.086)*5.0*profile;
}
vec4 clouds(vec3 origin,vec3 dir) {
    float cover=frame.zenith.a;
    if(cover<0.001 || dir.y<0.005) return vec4(0);
    float mu=sqrt(dir.y*dir.y+0.012);
    vec3 start=origin*0.001+dir*(max(0.01,1.25-origin.y*0.001)/mu);
    start.xz-=frame.horizon.w*frame.sun.w*vec2(0.009,0.0032);
    start.xz+=vec2(2.46,6.49);
    int steps=frame.options.x<0.5?10:frame.options.x<1.5?16:frame.options.x<2.5?32:64;
    if(draw.view==1u) steps=max(8,steps/2);
    float ds=1.08/(mu*float(steps));
    vec3 sun=frame.sun.xyz;
    float cosTheta=max(0.0,dot(dir,sun));
    float phase=0.8+0.58*pow(cosTheta,8.0)+2.15*pow(cosTheta,52.0);
    float t=1.0;
    vec3 scattered=vec3(0);
    float jitter=mix(0.5,hash12(gl_FragCoord.xy),0.19);
    for(int i=0;i<steps;i++) {
        float h=(float(i)+jitter)/float(steps);
        vec3 p=start+dir*(h*1.08/mu);
        float density=field(p,h,cover);
        if(density<=0.0) continue;
        float lightSample=field(p+sun*0.18,h+sun.y*0.165,cover);
        float opticalDepth=max(0.0,lightSample)*5.9;
        if(frame.options.x>1.5) {
            float distanceSample=field(p+sun*0.53,h+sun.y*0.49,cover);
            opticalDepth+=max(0.0,distanceSample)*3.2;
        }
        float inscatter=exp(-opticalDepth);
        float rim=sat((density-lightSample)*1.95);
        float powder=1.0-exp(-max(0.0,density)*6.0);
        vec3 ambient=mix(frame.fog.rgb*0.51,frame.horizon.rgb*0.85,h);
        vec3 lighting=ambient+frame.sunlight.rgb*(inscatter*(0.18+powder*0.15)+rim*0.08+0.019)*phase;
        float attenuate=exp(-density*ds*6.5);
        scattered+=t*(1.0-attenuate)*lighting;
        t*=attenuate;
        if(t<0.012) break;
    }
    return vec4(scattered,1.0-t)*smoothstep(0.008,0.19,dir.y);
}
vec3 stars(vec3 d) {
    vec2 p=d.xz/(d.y+1.04)*580.0;
    vec2 cell=floor(p);
    vec4 s=texelFetch(randomMap,ivec2(cell)&ivec2(255),0);
    vec2 q=fract(p)-s.rg*0.66-0.17;
    float star=smoothstep(0.982,1.0,s.b)*exp(-dot(q,q)*80.0);
    float band=square(dot(d,normalize(vec3(0.6,0.35,0.53))));
    float dust=exp(-band*22.0)*square(fbm(d.xz*12.0))*0.25;
    return (mix(vec3(0.47,0.70,1),vec3(1,0.83,0.66),s.a)*star*3.0+
            vec3(0.37,0.49,1.1)*dust)*smoothstep(0.0,0.3,d.y);
}
vec3 moon(vec3 dir,float radius) {
    vec3 light=frame.sun.xyz;
    vec3 axis=abs(light.y)<0.98?vec3(0,1,0):vec3(0,0,1);
    vec3 east=normalize(cross(axis,light));
    vec3 north=cross(light,east);
    vec2 q=vec2(dot(dir,east),dot(dir,north))/max(radius,0.0001);
    float z=sqrt(max(0.0,1.0-dot(q,q)));
    vec3 n=vec3(q,z);
    float seas=smoothstep(0.42,0.61,fbm(q*2.68+4.83));
    float dust=fbm(q*16.7)*0.31+noise2(q*46.0)*0.058;
    float lightness=0.76+max(0.0,dot(n,normalize(vec3(-0.32,0.25,0.97))))*0.78;
    return vec3(1.14,1.18,1.29)*(lightness+dust-0.69*seas);
}
vec3 aurora(vec3 d) {
    if(d.y<=0.025 || frame.shadowInfo.w<0.001) return vec3(0);
    vec3 col=vec3(0);
    float time=frame.sun.w*0.032;
    for(int i=0;i<18;i++) {
        float h=float(i)/17.0;
        vec2 p=(d.xz/max(0.04,d.y))*(0.53+h*0.67);
        float ripple=sin(p.x*2.9+time*0.81)*0.21+0.167*sin(p.x*5.27+time);
        float ribbon=p.y+1.4+ripple+0.42*noise2(p*2.48+time*0.3);
        float curtain=exp(-ribbon*ribbon*44.0)*(0.38+noise2(vec2(p.x*19.0+time,3.1)));
        float envelope=(1.0-h)*smoothstep(-0.05,0.13,h);
        vec3 hue=mix(vec3(0.055,1.0,0.67),vec3(0.45,0.15,1.0),h*h);
        col+=hue*curtain*envelope;
    }
    return col*0.103*frame.shadowInfo.w*smoothstep(0.05,0.3,d.y);
}
void main() {
    vec3 dir=ray(uv,draw.view);
    if(frame.panorama.w>=0.0) {
        outColor=vec4(radiance(dir,0.0),1);
        return;
    }
    float night=frame.ambient.a;
    float mu=sat(dir.y);
    float sun=max(dot(dir,frame.sun.xyz),0.0);
    float elevation=1.0-exp(-5.5*pow(mu,0.86));
    vec3 sky=mix(frame.horizon.rgb,frame.zenith.rgb,elevation);
    float haze=0.038*pow(sun,5.0)+0.10*pow(sun,32.0)+0.36*pow(sun,400.0);
    sky+=frame.sunlight.rgb*haze;
    if(night>0.0 && dir.y>0.0) sky+=stars(dir)*night;
    sky+=aurora(dir);
    float radius=frame.sunlight.a*mix(1.0,2.3,night);
    float sunDist=length(dir-frame.sun.xyz);
    float disc=1.0-smoothstep(radius-0.001,radius+0.001,sunDist);
    if(disc>0.0) {
        vec3 body=9.0*frame.sunlight.rgb;
        if(night>0.0) body=mix(body,moon(dir,radius),night);
        sky=mix(sky,body,disc);
    }
    sky+=vec3(0.28,0.55,1.0)*night*exp(-sunDist*19.0)*0.35;
    vec4 cloud=clouds(frame.eye[draw.view].xyz,dir);
    sky=sky*(1.0-cloud.a)+cloud.rgb;
    float wisps=smoothstep(0.54,0.78,fbm(dir.xz*vec2(3,4.5)/max(0.04,mu)));
    sky+=wisps*frame.horizon.rgb*0.065*smoothstep(0.03,0.4,mu)*(1.0-cloud.a)*frame.zenith.a;
    outColor=vec4(sky,1);
}
