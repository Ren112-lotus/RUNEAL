#include "light.glsl"
layout(location=0) in vec3 world;
layout(location=1) in vec3 n;
layout(location=2) in vec2 tex;
layout(location=3) in vec4 tint;
layout(location=4) in float ao;
layout(location=5) flat in uint ref;
layout(location=0) out vec4 outColor;

const int LEAF=1, ROCK=2, WOOD=3, GROUND=4, SNOW=5, TILE=6, UNLIT=7, PAPER=8, BARK=9, BLOSSOM=10;
const int BRONZE=11, GRANITE=12, MOSS=13;

vec3 ggx(vec3 f0,float rough,float ndv,float ndl,float ndh,float ldh) {
    float a2=max(0.002,square(square(rough)));
    float d=a2/(PI*square(ndh*ndh*(a2-1.0)+1.0));
    float v=0.5/max(1e-5,ndl*sqrt(ndv*ndv*(1.0-a2)+a2)+ndv*sqrt(ndl*ndl*(1.0-a2)+a2));
    vec3 f=mix(f0,vec3(1.0),pow5(1.0-ldh));
    return d*v*f;
}
vec3 diffuseLight(vec3 N) {
    vec3 d=panoramaDirection(N);
    vec3 value=frame.diffuseSH[0].rgb+frame.diffuseSH[1].rgb*d.x+frame.diffuseSH[2].rgb*d.y+
        frame.diffuseSH[3].rgb*d.z+frame.diffuseSH[4].rgb*d.x*d.y+frame.diffuseSH[5].rgb*d.y*d.z+
        frame.diffuseSH[6].rgb*d.z*d.x+frame.diffuseSH[7].rgb*(3.0*d.y*d.y-1.0)+
        frame.diffuseSH[8].rgb*(d.x*d.x-d.z*d.z);
    return max(vec3(0),value)*frame.panorama.z;
}
// Analytic fit to the preintegrated GGX BRDF (Karis, 2014).
vec3 environmentBRDF(vec3 f0,float rough,float ndv) {
    vec4 r=rough*vec4(-1,-0.0275,-0.572,0.022)+vec4(1,0.0425,1.04,-0.04);
    float v=min(r.x*r.x,exp2(-9.28*ndv))*r.x+r.y;
    vec2 ab=vec2(-1.04,1.04)*v+r.zw;
    return max(vec3(0),f0*ab.x+ab.y);
}
vec3 applyNormalMap(vec3 N,vec2 uv,float scale) {
    vec3 dp1=dFdx(world),dp2=dFdy(world);
    vec2 dt1=dFdx(uv),dt2=dFdy(uv);
    vec3 a=cross(dp2,N),b=cross(N,dp1);
    vec3 T=a*dt1.x+b*dt2.x;
    vec3 B=a*dt1.y+b*dt2.y;
    float inv=inversesqrt(max(1e-12,max(dot(T,T),dot(B,B))));
    vec3 map=texture(normalMap,uv).xyz*2.0-1.0;
    return normalize(N*map.z+(T*map.x+B*map.y)*inv*scale);
}
#ifndef RUNEAL_SMOOTH
#define MUTABLE(T) inout T
uint hash(uint v) {
    v^=v>>16; v*=0x7feb352du;
    v^=v>>15; v*=0x846ca68bu;
    return v^(v>>16);
}
float unit(uint x) {return float(x>>8)*(1.0/16777216.0);}
#include "trace_noise.glsl"
#include "material_detail.glsl"
#endif

void main() {
    if(draw.view==1u && world.y<frame.water.x-0.035) discard;
    Material m=materials[draw.material];
    vec2 uv=tex*m.extra.x;
    vec4 base=tint*m.albedo;
    int maps=int(m.extra.w);
    float alpha=1.0;
    if((maps & 1)!=0) {
        vec4 t=texture(albedoMap,uv);
        alpha=max(1e-5,t.a);
        vec3 paint=draw.atlas!=0u?t.rgb*t.rgb*(4.0/(alpha*alpha)):linearize(t.rgb);
        base*=vec4(paint,t.a);
    }
    if(base.a<cutoffFor(m.emission.a,tex,gl_FragCoord.xy)) discard;
    if(m.flags.y>0.5 && frame.water.w>0.5 && world.y<frame.water.x) discard;
    float ambientOcclusion=ao;
    if((maps & 8)!=0) ambientOcclusion*=mix(1.0,texture(occlusionMap,uv).r,m.flags.x);
    vec3 albedo=base.rgb;
    vec2 mr=m.params.xy;
    if((maps & 2)!=0) mr*=texture(metalRoughMap,uv).gb;
    float rough=clamp(mr.x,0.07,1.0), metal=sat(mr.y);
    vec3 emission=m.emission.rgb;
    if((maps & 4)!=0) emission*=linearize(texture(emissionMap,uv).rgb);
    int kind=int(m.params.w);
    vec3 eye=frame.eye[draw.view].xyz;
    vec3 L=frame.sun.xyz;
    float distance=length(eye-world);
    vec3 V=(eye-world)/max(distance,0.0001);
    vec3 N=normalize(n);
    if(draw.atlas!=0u) {
        vec4 encoded=texture(normalMap,uv)/alpha;
        vec3 source=encoded.xyz*2.0-1.0;
        mat3 rotation=transpose(inverse(mat3(loadInstance(ref).model)));
        N=normalize(rotation*(dot(source,source)<1e-6?vec3(0,1,0):source));
        ambientOcclusion*=sat(encoded.w);
    }
    if(kind!=LEAF && dot(N,V)<-0.015) N=-N;
    if(draw.atlas==0u && m.extra.z>0.5) N=applyNormalMap(N,uv,m.params.z);
#ifndef RUNEAL_SMOOTH
    if((kind>=ROCK && kind<=TILE) || kind==BARK || (kind>=BRONZE && kind<=MOSS)) {
        vec3 e1=dFdx(world),e2=dFdy(world);
        vec2 a=dFdx(uv),b=dFdy(uv);
        float det=a.x*b.y-a.y*b.x;
        vec3 du=vec3(0),dv=vec3(0);
        if(abs(det)>1e-13) {
            du=(b.y*e1-a.y*e2)/det;
            dv=(a.x*e2-b.x*e1)/det;
        }
        float width=0.5*sqrt(length(cross(e1,e2)));
        relief(uint(kind),world,uv,du,dv,width,albedo,N,rough,metal);
    }
    if(kind==PAPER) {
        float width=0.5*sqrt(length(cross(dFdx(world),dFdy(world))));
        lanternPaper(world,uv,abs(dot(N,V)),width,albedo,emission);
    }
#endif

    vec3 H=normalize(V+L);
    float ndl=dot(N,L), ndv=max(0.04,dot(N,V));
    float shadow=visibility(world,N)*cloudShade(world);
    float dielectric=square((m.flags.z-1.0)/(m.flags.z+1.0));
    float transparency=m.flags.w*(1.0-metal);
    vec3 f0=mix(vec3(dielectric),albedo,metal);
    vec3 diffuse=albedo*(1.0-metal)*(1.0-transparency);
    vec3 spec=ggx(f0,rough,ndv,sat(ndl),sat(dot(N,H)),sat(dot(L,H)))*sat(ndl);
    float facing=sat(ndl);
    float skyLight=0.5+N.y*0.5;
    vec3 irradiance=mix(frame.ambient.rgb*vec3(0.58,0.49,0.39),frame.ambient.rgb,skyLight);
    if(kind==LEAF || kind==BLOSSOM) {
        float transmission=pow(max(0.0,dot(-V,L)),4.0)*0.56;
        facing=0.19+0.79*max(ndl,0.0)+max(0.0,-ndl)*0.25+transmission;
        spec*=0.24;
        // Diffuse transmission through the crown, including sunlit outer leaves.
        irradiance+=frame.ambient.rgb*0.48+frame.sunlight.rgb*0.039;
        shadow=mix(0.105,1.0,shadow);
    }
    vec3 bounce=frame.sunlight.rgb*vec3(0.022,0.016,0.009)*(1.0-skyLight);
    vec3 ambient=(irradiance+bounce)*diffuse*m.extra.y;
    vec3 R=reflect(-V,N);
    vec3 env=mix(frame.horizon.rgb,frame.zenith.rgb,sat(R.y)*0.82);
    env*=mix(0.18,1.0,smoothstep(-0.6,0.32,R.y));
    ambient+=env*mix(f0,vec3(max(1.0-rough,0.04)),pow5(1.0-ndv))*(1.0-0.68*rough);
    if(frame.panorama.w>=0.0) {
        vec3 fresnel=environmentBRDF(f0,rough,ndv);
        vec3 skylight=diffuseLight(N);
        if(kind==LEAF || kind==BLOSSOM) skylight+=diffuseLight(-N)*0.28;
        ambient=(skylight*diffuse*(1.0-fresnel)+radiance(R,rough)*fresnel)*m.extra.y;
    }
    vec3 color=ambient*ambientOcclusion+frame.sunlight.rgb*shadow*(diffuse*facing/PI+spec)*mix(0.56,1.0,ao);

    uint litTiles=lightMask(gl_FragCoord.xy,draw.view);
    while(litTiles!=0u) {
        int i=findLSB(litTiles);
        litTiles&=litTiles-1u;
        PointLight light=frame.lights[i];
        vec3 delta=light.positionRadius.xyz-world;
        float d2=dot(delta,delta);
        float falloff=sat(1.0-d2/max(square(light.positionRadius.w),0.001));
        if(falloff<=0.0) continue;
        vec3 dir=delta*inversesqrt(max(d2,1e-6));
        vec3 halfway=normalize(dir+V);
        float nDotL=sat(dot(dir,N));
        vec3 brdf=diffuse/PI+ggx(f0,rough,ndv,nDotL,sat(dot(N,halfway)),sat(dot(dir,halfway)));
        color+=brdf*nDotL*light.colorPower.rgb*light.colorPower.w*square(falloff)/(0.18+d2);
    }
    if(kind==UNLIT) color=albedo;
    color+=emission;
    // Forward pass approximation for the interactive renderer. The
    // photographic pass resolves the actual transmitted ray.
    float opacity=1.0-transparency*(1.0-mix(dielectric,1.0,pow5(1.0-sat(ndv))));
    color/=max(opacity,0.01);
    outColor=vec4(air(max(color,vec3(0)),eye,world),m.flags.y>0.5?base.a*opacity:1.0);
}
