// Radiance is in the same scene-linear units as the emitters and the sun.
// The solar disc is integrated explicitly for non-delta BSDFs.
#include "celestial.glsl"
vec3 skyLight(vec3 v,bool showDisc) {
    vec3 sun=vec3(frame.sun);
    float angle2=dot(v-sun,v-sun);
    float r2=sq(frame.sun.w);
    float night=frame.ambient.w;
    float h=max(v.y,0.0f);
    float visibility=1.0f;
    vec3 result;
    if(frame.panorama.w>=0.0f) {
        vec3 direction=vec3(frame.panorama.x*v.x-frame.panorama.y*v.z,v.y,
                            frame.panorama.y*v.x+frame.panorama.x*v.z);
        vec4 sky=fetchSky(direction);
        result=vec3(sky)*frame.panorama.z;
        visibility=sky.w;
    } else {
        float falloff=exp(-4.5f*h);
        result=mix(vec3(frame.zenith),vec3(frame.horizon),falloff);
        result+=(0.017f/(0.053f+angle2)+0.012f*exp(-3.0f*angle2))*vec3(frame.sunlight);
        if(frame.sunlight.w>0.0f && v.y>0.0f) {
            vec3 q=v*3.6f/(0.17f+h);
            q.x+=frame.eye.w*0.012f*frame.horizon.w;
            float noise=fractal(q,showDisc?6:3);
            float density=smoothstep(0.0f,0.255f,noise-0.73f+0.69f*frame.sunlight.w);
            vec3 cloud=vec3(frame.ambient)*0.65f+vec3(frame.sunlight)*(0.15f+0.15f*(1.0f-density));
            visibility=1.0f-density*smoothstep(0.0f,0.17f,h);
            result=mix(cloud,result,visibility);
        }
        result=mix(vec3(frame.fog)*0.5f,result,smoothstep(-0.12f,0.0f,v.y));
    }
    if(showDisc && night>0.0f && frame.panorama.w!=0.0f && angle2>=r2)
        result+=stars(v)*(night*visibility);
    if(showDisc && angle2<r2 && visibility>0.0f) {
        float limb=sqrt(sat(1.0f-angle2/r2));
        float albedo=0.48f+0.52f*limb;
        float radiance=min(870.0f,1.0f/(PI*max(r2,0.000001f)));
        vec3 disc=vec3(frame.sunlight)*albedo*radiance;
        if(night>0.0f) disc=mix(disc,lunarRadiance(sun,v,limb),night);
        result+=disc*visibility;
    }
    return result;
}

// The integral of an exponential height profile along a ray. Using a
// series near horizontal avoids subtracting nearly equal quantities.
float column(float heightChange) {
    if(abs(heightChange)<0.01f) return 1.0f-heightChange*(0.5f-heightChange/6.0f);
    return (1.0f-exp(-heightChange))/heightChange;
}
float integralDensity(float a,float b,float height) {
    return exp(-min(a,b)/height)*column(abs(a-b)/height);
}

float lakeMist(vec3 p) {
    // Low sheets rolling along the lake are much wider than they are tall.
    float speed=frame.eye.w*frame.horizon.w;
    vec3 q=(p+vec3(0.17f,0.0f,-0.073f)*speed)*vec3(0.048f,0.185f,0.052f);
    float bank=field(q*0.53f+vec3(4.78f,3.9f,0.091f));
    q+=vec3(1.02f,0.42f,0.64f)*(bank-0.5f);
    float streak=fractal(q,4);
    float density=smoothstep(0.31f,0.785f,0.67f*streak+0.39f*bank);
    return mix(1.0f,0.043f+2.38f*density,frame.aerial.z);
}

float phaseHG(float mu,float g) {
    float m=max(1e-7f,1.0f+g*g-2.0f*g*mu);
    return (1.0f-g*g)/(4.0f*PI*m*sqrt(m));
}

// Front-to-back radiative transfer through two exponential atmospheres.
// Integrate the density of each layer exactly, then stratify the shadow
// and turbulence samples. On sky rays don't count the baked atmosphere
// twice; the lower, spatially varying layer still lies in front of it.
void airSegment(vec3 p,vec3 v,float distance,bool cameraRay,bool skyRay,uint index,
                MUTABLE(vec3) throughput,MUTABLE(vec3) radiance) {
    float aerosol=skyRay?0.0f:frame.fog.w;
    float mist=frame.aerial.x;
    if(aerosol+mist<=0.0f) return;
    float start=max(0.0f,p.y-frame.water.x);
    if(skyRay) {
        if(!cameraRay || (start>frame.aerial.y*7.0f && v.y>=0.0f)) return;
        float edge=max(0.0f,(frame.aerial.y*7.0f-start)/max(v.y,0.0001f));
        distance=min(distance,v.y>0.0f?min(edge,660.0f):660.0f);
    }
    float finish=max(0.0f,p.y+v.y*distance-frame.water.x);
    float hazeColumn=distance*aerosol*integralDensity(start,finish,frame.mist.x);
    float lowColumn=distance*mist*integralDensity(start,finish,frame.aerial.y);
    if(hazeColumn+lowColumn<0.00002f) return;
    vec3 extinction=vec3(0.775f,0.941f,1.18f);
    vec3 sun=vec3(frame.sun);
    float mu=clamp(dot(v,sun),-1.0f,1.0f);
    if(!cameraRay) {
        vec3 trans=exp(-extinction*hazeColumn-lowColumn);
        vec3 ambient=vec3(frame.fog)*0.58f+vec3(frame.ambient)*0.28f;
        radiance+=throughput*(vec3(1)-trans)*ambient;
        throughput*=trans;
        return;
    }
    vec3 hazeAmbient=vec3(frame.fog)*(0.52f+0.19f*mu*mu);
    vec3 lowAmbient=vec3(frame.ambient)*0.61f+vec3(frame.fog)*0.178f;
    vec3 power=vec3(frame.sunlight)*(frame.mist.y*cloudVisibility(p+v*(distance*0.34f),sun));
    float g=frame.aerial.w;
    float phase=phaseHG(mu,g);
    vec3 hazeLit=power*(phase*3.15f+0.102f);
    vec3 lowLit=power*(phase*4.42f+0.43f);
    uint count=frame.settings.w;
    bool shafts=frame.mist.y>0.0f && max3(power)>0.0f;
    if(!shafts && lowColumn<0.0005f) count=1u;
    vec2 offset=samples2D(index*4u+239u);
    vec3 light=sampleDiskDirection(sun,frame.sun.w,samples2D(index*4u+240u));
    float exponent=1.0f+min(2.8f,abs(finish-start)/(lowColumn>0.004f?
                                frame.aerial.y*5.0f:frame.mist.x*3.0f));
    bool ascending=finish>=start;
    float lo=0.0f;
    float h0=start;
    for(uint i=0u;i<count;i++) {
        float u=float(i+1u)/float(count);
        float hi=ascending?pow(u,exponent):1.0f-pow(1.0f-u,exponent);
        float h1=mix(start,finish,hi);
        float dt=distance*(hi-lo);
        float weight=fract(offset.x+0.618033989f*float(i));
        vec3 point=p+v*(distance*mix(lo,hi,weight));
        vec3 dry=extinction*(dt*aerosol*integralDensity(h0,h1,frame.mist.x));
        float wet=0.0f;
        if(lowColumn>0.0001f && min(h0,h1)<frame.aerial.y*8.0f) {
            wet=dt*mist*integralDensity(h0,h1,frame.aerial.y)*lakeMist(point);
        }
        vec3 tau=dry+wet;
        if(max3(tau)>1.e-7f) {
            float lit=(shafts && !blocked(point,light,frame.mist.w))?1.0f:0.0f;
            vec3 source=(dry*(hazeAmbient+hazeLit*lit)+wet*(lowAmbient+lowLit*lit));
            vec3 trans=exp(-tau);
            radiance+=throughput*(vec3(1)-trans)*(source/max(tau,vec3(1.e-8f)));
            throughput*=trans;
        }
        h0=h1;
        lo=hi;
        if(max3(throughput)<0.00001f) break;
    }
}
