#include "trace_sampler.glsl"
// Project to a representative altitude to retain cloud parallax across
// the landscape. The angular solar sample resolves penumbrae consistently
// with the same cloud transmittance used to draw the sky.
float cloudVisibility(vec3 p,vec3 light) {
    if(frame.panorama.w<=0.5f || light.y<=0.001f || p.y>=2410.0f) return 1.0f;
    vec3 v=normalize(p+light*((2410.0f-p.y)/light.y));
    return fetchSky(vec3(frame.panorama.x*v.x-frame.panorama.y*v.z,v.y,
                         frame.panorama.y*v.x+frame.panorama.x*v.z)).w;
}
#include "trace_bsdf.glsl"
#include "trace_water.glsl"
#include "trace_sky.glsl"

vec3 limitEnergy(vec3 light,float peak) {
    return light*(peak/max(peak,max3(light)));
}
// Smooth shells and rough glass share the visible-normal distribution
// with the glossy BRDF. Select Fresnel reflection or Snell refraction,
// including total internal reflection. A thin uncoated sheet collapses
// the infinite series of internal reflections to 2F/(1+F).
bool dielectric(CONST_IN(Hit) h,float eta,vec2 xi,float choice,
                MUTABLE(vec3) v,MUTABLE(vec3) energy,MUTABLE(float) cone) {
    bool sheet=h.thickness==0.0f;
    float alpha=sq(h.rough);
    vec3 m=h.rough<=0.055f?h.normal:visibleNormal(h.normal,-v,alpha,xi);
    float fresnel=dielectricFresnel(sat(-dot(m,v)),eta);
    if(sheet) fresnel=2.0f*fresnel/(1.0f+fresnel);
    cone+=alpha*0.041f;
    if(choice<fresnel) {
        vec3 r=reflect(v,m);
        v=dot(r,h.geometric)>0.0f?r:reflect(v,h.geometric);
        return false;
    }
    if(sheet) {
        vec3 through=safeNormal(v+(h.normal-m)*(1.0f-eta),v);
        if(dot(through,h.geometric)<0.0f) v=through;
    } else {
        vec3 through=refract(v,m,eta);
        if(dot(through,h.geometric)>=0.0f) through=refract(v,h.geometric,eta);
        if(dot(through,h.geometric)>=0.0f) {
            v=reflect(v,h.geometric);
            return false;
        }
        v=through;
        energy*=sq(eta);
    }
    if(h.thickness>=0.0f) energy*=clamp(h.base,vec3(0),vec3(1));
    return true;
}
void integrate(uvec2 coord,uint sequence,MUTABLE(Pixel) result) {
    sequence+=frame.settings.z;
    sequenceIndex=sequence;
    sequenceKey=hash(hash(coord.x+frame.screen.x*coord.y)+frame.settings.x);
    rng=hash(sequenceKey+sequence*0x7cf53a27u);
    vec2 uv=(vec2(coord)+samples2D(0u))/vec2(frame.screen)*2.0f-1.0f;
    vec3 p=vec3(frame.eye);
    vec3 v=vec3(frame.forward)+frame.forward.w*(uv.x*frame.right.w*vec3(frame.right)-uv.y*vec3(frame.up));
    if(frame.lens.x>0.0f) {
        vec2 lens=apertureSample(samples2D(1u),frame.lens.w)*frame.lens.x;
        vec3 offset=vec3(frame.right)*lens.x+vec3(frame.up)*lens.y;
        p+=offset;
        v-=offset/frame.lens.y;
    }
    v=normalize(v);
    vec3 radiance=vec3(0),albedo=vec3(0),normal=vec3(0);
    float depth=frame.mist.w;
    bool wet=frame.water.w>0.5f && p.y<frame.water.x;
    float waveBound=frame.deep.w*frame.water.y;
    if(frame.water.w>0.5f && abs(p.y-frame.water.x)<waveBound)
        wet=p.y<frame.water.x+lakeWaves(vec2(p.x,p.z),frame.water.y,0.0f).z;
    vec3 otherOrigin=vec3(0),otherDir=vec3(0),otherPower=vec3(0);
    float otherWeight=0.0f;
    // Deterministically split the primary lake interface. Each lobe receives
    // its own full path, including volumetrics and the bounce budget. Further
    // dielectric events on either path are importance sampled.
    for(uint branch=0u;branch<2u;branch++) {
        float cone=frame.up.w*0.5f;
        vec3 throughput=vec3(1);
        float guide=1.0f;
        uint mask=PRIMARY;
        if(branch==1u) {
            if(otherWeight<=0.0f) break;
            p=otherOrigin;
            v=otherDir;
            guide=otherWeight;
            throughput=otherPower;
            mask=REFLECTION;
            wet=true;
        }
        uint b=0u;
        // The outside medium is air or water. Four nested dielectric
        // layers fit between it and the current light path.
        vec4 media[4];
        uint layers=0u;
        for(uint stepIndex=0u;stepIndex<frame.screen.w+10u;stepIndex++) {
            uint sampleDomain=branch*199u+stepIndex;
            bool primary=branch==0u && stepIndex==0u;
            float nearT=primary?frame.mist.z:0.000008f;
            float plane=layers==0u?waterPlane(p,v,wet):-1.0f;
            float limit=frame.mist.w;
            float radius=0.0f;
            if(plane>0.0f) {
                radius=waveBound/abs(v.y);
                limit=min(limit,max(nearT+0.00001f,plane+radius));
            }
            Hit hit;
            bool found=trace(p,v,nearT,limit,mask,false,cone,hit);
            float distance=found?hit.distance:frame.mist.w;
            vec3 wave=vec3(0,1,0);
            if(plane>0.0f && plane-radius<distance) {
                float surface=waterDistance(p,v,wet,plane,cone,wave);
                if(surface<distance) {
                    distance=surface;
                    found=false;
                }
            }
            bool inScene=distance<frame.mist.w;
            if(primary) depth=distance;
            if(layers>0u) throughput*=exp(-vec3(media[layers-1u])*distance);
            else if(wet) waterVolume(p,v,distance,sampleDomain,b==0u,throughput,radiance);
            else airSegment(p,v,distance,b==0u,!inScene,sampleDomain,throughput,radiance);
            if(!found) {
                if(!inScene) {
                    vec3 light=skyLight(v,b==0u);
                    if(b==0u) albedo+=guide*clamp(light,vec3(0),vec3(1));
                    radiance+=throughput*light;
                    break;
                }
                p+=v*distance;
                if(primary && !wet) {
                    float eta=1.0f/1.333f;
                    float f=dielectricFresnel(sat(-dot(wave,v)),eta);
                    otherWeight=1.0f-f;
                    otherDir=awayFromWater(refract(v,wave,eta),true);
                    otherOrigin=p+otherDir*epsilon(p);
                    otherPower=throughput*(otherWeight*sq(eta));
                    guide=f;
                    v=awayFromWater(reflect(v,wave),false);
                    throughput*=f;
                } else {
                    waterBoundary(wave,samples2D(2u+sampleDomain*3u).x,wet,v,throughput);
                }
                p+=v*epsilon(p);
                mask=REFLECTION;
                continue;
            }
            if(hit.transmission>0.0f && (hit.transmission>=1.0f || random()<hit.transmission)) {
                radiance+=throughput*hit.emission;
                float outside=wet?1.333f:1.0f;
                bool exiting=hit.thickness<0.0f;
                float from=layers>0u?media[layers-1u].w:(exiting?hit.ior:outside);
                float to=exiting?(layers>1u?media[layers-2u].w:outside):hit.ior;
                vec2 xi=samples2D(2u+sampleDomain*3u);
                float choice=samples2D(3u+sampleDomain*3u).x;
                bool crossing=dielectric(hit,from/to,xi,choice,v,throughput,cone);
                if(crossing && exiting && layers>0u) --layers;
                else if(crossing && hit.thickness>0.0f && layers<4u)
                    media[layers++]=vec4(hit.extinction,hit.ior);
                p=hit.p+hit.geometric*((crossing?-0.22f:0.22f)*epsilon(hit.p));
                mask=REFLECTION;
                continue;
            }
            if(b==0u) {
                albedo+=guide*clamp(hit.base+hit.emission,vec3(0),vec3(1));
                normal+=guide*hit.normal;
            }
            vec3 contribution=hit.emission;
            if(hit.type!=UNLIT) {
                vec3 sun=sampleDiskDirection(vec3(frame.sun),frame.sun.w,samples2D(3u+sampleDomain*3u));
                vec3 power=vec3(frame.sunlight)*cloudVisibility(hit.p,sun);
                if(max3(power)>0.0f) {
                    if(wet) contribution+=bottomLight(hit,-v,sun,power);
                    else contribution+=directLight(hit,-v,sun,frame.mist.w,power);
                }
                if(frame.settings.y>0u && hit.type!=PAPER) contribution+=localLight(hit,-v);
            }
            radiance+=limitEnergy(throughput*contribution,b==0u?frame.lens.z*4.0f:frame.lens.z);
            if(++b>=frame.screen.w || hit.type==UNLIT) break;
            vec3 wi;
            if(!scatter(hit,-v,samples2D(4u+sampleDomain*3u),wi,throughput,cone)) break;
            if(b>=2u) {
                float probability=clamp(max3(throughput),0.10f,0.92f);
                if(random()>=probability) break;
                throughput/=probability;
            }
            p=offsetPoint(hit,wi);
            v=wi;
            mask=REFLECTION;
        }
    }
    if(!(max3(radiance)<1e12f)) radiance=vec3(0);
    result.color+=vec4(max(vec3(0),radiance),1.0f);
    result.albedo+=vec4(albedo,1.0f);
    result.normal+=vec4(normal,depth);
}
