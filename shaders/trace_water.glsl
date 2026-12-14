float waveClock() { return frame.eye.w; }
#include "lake_profile.glsl"
float waterPlane(vec3 p,vec3 v,bool wet) {
    if(frame.water.w<=0.5f || (wet?v.y<1.e-5f:v.y>-1.e-5f)) return -1.0f;
    return (frame.water.x-p.y)/v.y;
}
float waterDistance(vec3 p,vec3 v,bool wet,float plane,float cone,OUTPUT(vec3) n) {
    float t=plane;
    n=vec3(0,1,0);
    if(frame.water.y>0.0f) {
        float incidence=abs(v.y);
        float strength=frame.water.y*smoothstep(0.001f,0.068f,incidence);
        float footprint=max(0.0f,t*cone)*0.32f/sqrt(max(0.137f,incidence));
        vec2 start=vec2(p.x,p.z),axis=vec2(v.x,v.z);
        vec3 wave=vec3(0);
        // Bounded Newton steps solve y(t) = level + H(x(t),z(t)).
        for(int i=0;i<5;i++) {
            wave=lakeWaves(start+t*axis,strength,footprint);
            float residual=(t-plane)*v.y-wave.z;
            if(abs(residual)<0.000045f) break;
            float derivative=v.y-dot(axis,vec2(wave));
            derivative=sign(v.y)*max(sign(v.y)*derivative,0.43f*incidence);
            float dt=clamp(residual/derivative,-0.61f,0.61f);
            t-=dt;
        }
        n=normalize(vec3(-wave.x,1,-wave.y));
    }
    if(wet) n=-n;
    n=normalize(n-v*max(0.0f,dot(n,v)+0.0001f));
    return t>0.0001f && t<frame.mist.w?t:frame.mist.w;
}

float dielectricFresnel(float cosine,float eta) {
    if(abs(eta-1.0f)<1.e-6f) return 0.0f;
    float k=1.0f-sq(eta)*(1.0f-sq(cosine));
    if(k<=0.0f) return 1.0f;
    float ct=sqrt(k);
    float rs=(eta*cosine-ct)/(eta*cosine+ct);
    float rp=(cosine-eta*ct)/(cosine+eta*ct);
    return 0.5f*(sq(rs)+sq(rp));
}
vec3 awayFromWater(vec3 v,bool wet) {
    v.y=(wet?-1.0f:1.0f)*max(0.00001f,abs(v.y));
    return normalize(v);
}
void waterBoundary(vec3 n,float u,MUTABLE(bool) wet,MUTABLE(vec3) v,MUTABLE(vec3) throughput) {
    float eta=wet?1.333f:1.0f/1.333f;
    float f=dielectricFresnel(sat(-dot(n,v)),eta);
    float probability=f>=1.0f?1.0f:clamp(f,0.08f,0.92f);
    if(u<probability) {
        v=reflect(v,n);
        throughput*=f/probability;
    } else {
        v=refract(v,n,eta);
        throughput*=(1.0f-f)*sq(eta)/(1.0f-probability);
        wet=!wet;
    }
    v=awayFromWater(v,wet);
}

vec3 waterAbsorption(float t) {
    return exp(-vec3(2.12f,0.721f,0.58f)*t/frame.water.z);
}
float focusing(vec2 point,float depth) {
    if(frame.water.y<=0.0f || depth>4.8f) return 1.0f;
    vec2 uv=point/6.72f;
    float cell=clamp(depth/0.225f,0.0f,16.0f);
    uint hi=uint(min(floor(cell),15.0f));
    float a=hi==0u?1.0f:sunlightFlux(uv,hi-1u);
    float b=sunlightFlux(uv,hi);
    float flux=mix(a,b,cell-float(hi));
    return mix(flux,1.0f,smoothstep(2.4f,4.8f,depth));
}

// Actual refracted path to the light, including obstruction in both media.
// The per-pixel large-scale normal supplies the lateral offset for the
// smaller wave bands integrated by forward photon projection.
vec3 bottomLight(CONST_IN(Hit) h,vec3 wo,vec3 sun,vec3 power) {
    if(sun.y<0.00001f) return vec3(0);
    float depth=max(0.0f,frame.water.x-h.p.y);
    vec3 up=vec3(0,1,0);
    float eta=1.0f/1.333f;
    vec3 dir=-refract(-sun,up,eta);
    vec3 q=h.p+dir*(depth/dir.y);
    vec4 swell=spectralBand(vec2(q.x,q.z),0u,47.04f,0.01f)*frame.water.y*0.76f;
    vec3 n=normalize(vec3(-swell.x,1,-swell.y));
    float incidence=dot(n,sun);
    if(incidence<=0.0f) return vec3(0);
    dir=-refract(-sun,n,eta);
    float distance=max(0.0f,depth+swell.z)/max(0.2f,dir.y);
    q=h.p+dir*distance;
    if(!thin(h.type) && dot(h.geometric,dir)<=0.0f) return vec3(0);
    if(blocked(q+sun*0.0002f,sun,frame.mist.w)) return vec3(0);
    power*=shadowTint;
    float flux=focusing(vec2(q.x,q.z),depth);
    float convergence=clamp(1.0f+0.154f*depth*swell.w,0.43f,1.95f);
    float energy=(1.0f-dielectricFresnel(incidence,eta))*incidence/max(0.18f,dir.y);
    power*=waterAbsorption(distance)*(flux*energy*convergence);
    return distance>0.0004f?directLight(h,wo,dir,distance,power):response(h,wo,dir)*power;
}

void waterVolume(vec3 p,vec3 v,float t,uint dimension,bool first, MUTABLE(vec3) throughput,
                 MUTABLE(vec3) radiance) {
    vec3 trans=waterAbsorption(t);
    vec3 solar=vec3(frame.sun);
    vec3 daylight=vec3(frame.sunlight)*(max(0.0f,solar.y)*cloudVisibility(p,solar)/PI);
    float rate=0.91f/frame.water.z;
    float u=samples2D(dimension+431u).y;
    float travel=-log(max(1.e-6f,1.0f-u*(1.0f-exp(-rate*t))))/rate;
    vec3 q=p+travel*v;
    float depth=max(0.0f,frame.water.x-q.y);
    vec3 incoming=-refract(-solar,vec3(0,1,0),1.0f/1.333f);
    float exitDistance=depth/max(0.3f,incoming.y);
    vec3 entry=q+incoming*exitDistance;
    if(first && (blocked(entry,solar,frame.mist.w) ||
                 (exitDistance>0.002f && blocked(q,incoming,exitDistance)))) daylight=vec3(0);
    vec3 direct=daylight*waterAbsorption(exitDistance);
    vec3 ambient=vec3(frame.ambient)*waterAbsorption(depth*0.74f);
    vec3 scatter=mix(vec3(frame.deep),vec3(frame.shallow)*0.63f,exp(-t/frame.water.z));
    vec3 source=(ambient*1.45f+direct*1.59f)*scatter;
    radiance+=throughput*(vec3(1)-trans)*source;
    throughput*=trans;
    if(first && frame.shallow.w>0.0f && t<0.33f) {
        // Minute clusters of bubbles along the wetted water line.
        vec3 uv=vec3(p.x*34.1f,p.z*34.1f,frame.eye.w*0.42f);
        float foam=field(uv*0.27f)+0.47f*field(uv)+0.36f*field(uv*4.8f);
        float beach=1.0f-smoothstep(0.009f,0.33f,t);
        float amount=frame.shallow.w*sq(beach)*smoothstep(1.06f,1.41f,foam);
        radiance+=throughput*amount*(ambient+direct);
        throughput*=1.0f-amount;
    }
}

