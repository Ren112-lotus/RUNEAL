#version 460
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=1) uniform sampler3D volume;
layout(push_constant) uniform Sky {
    vec4 sun,radiance,ambient,zenith,horizon,fog,clouds,weather;
} env;

const float pi=3.14159265359;
const float planet=6360.0; // lengths in kilometres
const vec3 betaR=vec3(0.005802,0.013558,0.033100);
const vec3 betaO=vec3(0.000650,0.001881,0.000085);
const float base=1.55;
const float top=5.0;
float sq(float x) {return x*x;}
float sat(float x) {return clamp(x,0.0,1.0);}
float hash01(uint h) {
    h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
    return float(h>>8)*(1.0/16777216.0);
}
vec4 noise4(vec3 p) {return textureLod(volume,p,0.0);}
float phase(float mu,float g) {
    float k=1.0+g*g-2.0*g*mu;
    return (1.0-g*g)/(4.0*pi*k*sqrt(k));
}
float shell(float y,float height) {
    float b=planet*y;
    float c=(2.0*planet+height)*height;
    return c/(sqrt(b*b+c)+b);
}
float altitude(vec3 point) {
    return point.y+dot(point.xz,point.xz)/(2.0*planet);
}
// Approximated slant column along an upward direction through an
// exponential spherical shell. The grazing value remains finite.
float optical(float h,float mu,float H) {
    float inv=0.5*(mu+sqrt(mu*mu+2.54*H/planet));
    return exp(-h/H)*H/max(inv,0.007);
}
vec3 sunlight(float h,float mu) {
    float r=optical(h,mu,8.0);
    float m=optical(h,mu,1.2);
    float ozone=sat((40.0-h)/22.0)*14.0/sqrt(mu*mu+0.008);
    return exp(-r*betaR-0.00444*m*env.fog.w-ozone*betaO);
}
// Diffuse galactic light and absorbing dust lie outside the cloud shell.
// Individual stars are evaluated at the final ray's angular resolution.
vec3 galaxy(vec3 v) {
    vec3 q=v*vec3(0.8,0.6,1.0);
    vec3 warp=noise4(q*0.798+0.349).rgb-0.5;
    vec3 p=q+warp*0.071;
    float b=dot(v,normalize(vec3(0.78,-0.65,-0.08)));
    b+=warp.y*0.116;
    float mass=noise4(p*0.846+0.19).x;
    float ribs=noise4(p*2.47+0.215).x;
    float cold=noise4(p*7.696).r;
    float haze=noise4(p*17.181).r;
    float streak=exp(-4.8*abs(b))*(0.49*mass+0.31*ribs+0.18*cold);
    float nebula=exp(-sq(5.9*b))*(mass*0.76+ribs*0.48+0.5*cold+0.48*haze);
    float dust=0.62*mass+0.51*ribs+0.39*cold+0.31*haze;
    float gaps=exp(-sq(30.0*b+warp.x*6.9))*smoothstep(0.59,1.16,dust);
    vec3 blue=vec3(0.013,0.025,0.062);
    vec3 pearl=mix(vec3(0.026,0.023,0.056),vec3(0.14,0.085,0.071),sat(1.43*ribs-0.53));
    return (blue*streak+0.49*pearl*nebula*nebula)*(1.0-0.89*gaps);
}
vec3 airglow(vec3 v) {
    if(env.zenith.w<=0.0) return vec3(0);
    float inv=1.0/max(0.04,v.y);
    vec3 twilight=vec3(0);
    for(int i=0;i<16;i++) {
        float f=(float(i)+0.5)/16.0;
        vec2 p=v.xz*inv*(1.0+f*0.72);
        p.x+=0.011*env.weather.x;
        float warp=noise4(vec3(0.112*p,0.56)).r-0.5;
        float curl=noise4(vec3(0.28*p,0.72)).r-0.5;
        float wave=p.y+1.47+0.46*p.x+1.81*warp+0.913*curl;
        float sheet=exp(-9.37*abs(wave));
        float spark=noise4(vec3(p.x*3.71,0.61*p.y,warp)).x;
        float edge=0.5+spark*spark*2.21;
        vec3 colour=mix(vec3(0.074,0.831,0.461),vec3(0.48,0.135,0.56),smoothstep(0.29,0.93,f));
        twilight+=colour*(sheet*edge*exp(-1.4*f));
    }
    return twilight*env.zenith.w*0.113;
}
vec3 atmosphere(vec3 v,float mu) {
    float night=env.radiance.w;
    vec3 light=env.sun.xyz;
    vec3 solar=vec3(1.0,0.984,0.963)*max(env.radiance.r,env.radiance.b)*2.32;
    float rayPhase=(3.0/(16.0*pi))*(1.0+mu*mu);
    float miePhase=phase(mu,0.79);
    vec3 through=vec3(1);
    vec3 sum=vec3(0);
    float end=shell(v.y,97.0);
    float start=0.0;
    for(int i=1;i<=24;i++) {
        float stop=end*sq(float(i)/24.0);
        float len=stop-start;
        vec3 p=v*(0.5*(start+stop));
        float h=altitude(p);
        float solarMu=dot(normalize(p+vec3(0,planet,0)),light);
        vec3 beam=sunlight(h,solarMu)*solar;
        vec3 r=betaR*exp(-h/8.0);
        float m=0.00444*env.fog.w*exp(-h/1.2);
        vec3 ozone=betaO*sat(1.0-abs(h-25.0)/15.0);
        vec3 sigma=r+m+ozone;
        vec3 ext=exp(-sigma*len);
        vec3 source=beam*(r*rayPhase+0.9*m*miePhase);
        source+=env.ambient.rgb*(r+0.82*m)*(0.21+0.68*exp(-h/4.0));
        sum+=through*(1.0-ext)*source/max(sigma,vec3(1e-9));
        through*=ext;
        start=stop;
    }
    vec3 sky=sum+env.zenith.rgb*0.27*through;
    float rim=exp(-11.0*v.y);
    sky=mix(sky,env.horizon.rgb+sum*0.4,0.22*rim);
    if(night<=0.0) return sky;
    vec3 nightSky=mix(env.zenith.rgb*vec3(1.23,0.97,0.71),env.horizon.rgb*0.84,exp(-5.96*v.y));
    nightSky+=env.radiance.rgb*0.00186/(0.0048+1.0-mu);
    nightSky+=(galaxy(v)+airglow(v))*smoothstep(0.03,0.31,v.y);
    return mix(sky,nightSky,night);
}
float fbm(vec3 n) {return dot(n,vec3(0.625,0.25,0.125));}
const mat3 spin=mat3(0.00,-0.80,-0.60,
                     0.80, 0.36,-0.48,
                     0.60,-0.48, 0.64);
vec3 advect(vec3 p) {
    p.xz+=env.clouds.xy+env.horizon.w*env.weather.x*vec2(0.012,0.003);
    p.x+=p.y*0.31;
    return p*vec3(1,0.92,1)/env.clouds.z;
}
float density(vec3 point,bool coarse) {
    float altitude01=(point.y-base)/(top-base);
    if(altitude01<=0.0 || altitude01>=1.0) return 0.0;
    vec3 p=advect(point);
    vec4 weather=noise4(vec3(p.xz*0.020,0.36));
    float region=weather.r*0.76+weather.b*0.24;
    vec3 flow=spin*p;
    vec4 warp=noise4(flow*0.128+vec3(0.22,0.61,0.44))-0.5;
    float h=altitude01+0.075*warp.r+0.046*warp.a;
    float cap=0.27+0.72*smoothstep(0.32,0.83,region);
    float baseProfile=smoothstep(0.0,0.13,h);
    float profile=baseProfile*(1.0-smoothstep(cap*0.36,cap,h));
    if(profile<0.001 || h>cap) return 0.0;
    p+=warp.rgb*vec3(1.18,0.67,0.81);
    vec4 low=noise4(p*0.097+vec3(0.56,0.11,0.96));
    float cluster=low.x*0.82+fbm(low.yzw)*0.35;
    float cover=env.ambient.w*0.62+(region-0.50)*0.65;
    float shape=cluster+cover-0.736-0.28*(1.0-profile)-0.148*h;
    if(shape<=-0.115) return 0.0;
    vec4 billow=noise4(spin*p*0.29+vec3(0.1,0.6,0.29));
    float edge=fbm(billow.gba)-0.5;
    shape+=0.24*edge+0.155*(billow.x-0.5);
    if(!coarse) {
        vec4 detail=noise4(p*0.887+billow.rgb*0.19);
        vec4 erosion=noise4(spin*p*2.81+detail.gbr*0.24);
        float breakup=0.155*(fbm(detail.yzw)-0.5)+0.11*(detail.r-0.5);
        breakup+=0.08*(erosion.r+fbm(erosion.gba)-1.0);
        shape+=breakup;
    }
    return sat(shape*3.27+0.055)*profile*(0.74+0.51*billow.r);
}
float shadow(vec3 p) {
    vec3 l=env.sun.xyz;
    float t=0.015,stepLength=0.024;
    float mass=0;
    for(int i=0;i<13;i++) {
        vec3 q=p+l*t;
        if(q.y>=top) break;
        mass+=density(q,i>=5)*stepLength;
        if(mass>3.6) break;
        t+=stepLength;
        stepLength*=1.49;
    }
    return mass;
}
vec3 cirrus(vec3 sky,vec3 v,float mu,inout float beam) {
    if(env.clouds.w<=0.0) return sky;
    vec3 q=advect(v*shell(v.y,9.1));
    q.xz*=mat2(0.906,0.423,-0.423,0.906);
    vec3 warp=noise4(spin*q*0.019).xyz-0.5;
    q+=warp*2.8+noise4(spin*q*0.072).gbb*0.74;
    float w=noise4(q*vec3(0.026,0.049,0.121)+warp*0.5).x;
    w+=0.53*noise4(q*vec3(0.089,0.12,0.46)+warp).x;
    w+=0.34*noise4(q*vec3(0.21,0.33,1.14)).x;
    w+=0.18*noise4(q*1.59).x;
    float weight=env.clouds.w*smoothstep(0.97,1.59,w+0.94*warp.y)*smoothstep(0.04,0.22,v.y);
    vec3 high=env.ambient.rgb+env.radiance.rgb*(0.19+phase(mu,0.68)*0.55);
    beam*=1.0-sat(weight*0.71);
    return mix(sky,high,sat(weight*0.71));
}
vec3 march(vec3 sky,vec3 v,float mu,inout float beam) {
    float fade=smoothstep(0.014,0.089,v.y);
    if(fade==0.0 || env.ambient.w<0.001) return sky;
    float front=shell(v.y,base),back=shell(v.y,top);
    int count=int(env.weather.y);
    float dt=(back-front)/count;
    // Interleaved gradient noise becomes a visible lattice when magnified
    // through a telephoto lens. Stratify each ray with independent shifts.
    uint pixel=uint(gl_FragCoord.x)+uint(env.weather.z)*uint(gl_FragCoord.y);
    float trans=1.0;
    float meanDistance=0;
    vec3 sum=vec3(0);
    float mainPhase=0.65*phase(mu,0.64)+0.35*phase(mu,-0.24);
    float forward=phase(mu,0.93);
    vec3 solar=env.radiance.rgb*3.11;
    for(int i=0;i<count;i++) {
        float jitter=hash01(pixel+uint(i)*0xefa701d9u);
        float t=front+(float(i)+jitter)*dt;
        vec3 p=v*t;
        p.y=altitude(p);
        float mass=density(p,false);
        if(mass<0.0001) continue;
        float tau=mass*dt*13.8;
        float tauSun=shadow(p)*13.8;
        float high=sat((p.y-base)/(top-base));
        float powder=1.0-exp(-mass*2.8);
        // Three orders of increasingly isotropic, attenuated scattering.
        float direct=exp(-tauSun)*(mainPhase+0.038*forward);
        float scatter=direct+exp(-0.37*tauSun)*0.53*phase(mu,0.38)
                            +exp(-0.117*tauSun)*0.296*phase(mu,0.12);
        scatter*=1.0+0.49*powder*(1.0-sat(mu));
        vec3 skylight=mix(env.fog.rgb*0.115,env.ambient.rgb*1.47,sqrt(high));
        skylight*=0.43+0.91*exp(-mass*2.0);
        vec3 lighting=skylight+solar*scatter;
        float w=trans*(1.0-exp(-tau));
        sum+=lighting*w;
        meanDistance+=t*w;
        trans-=w;
        if(trans<0.00028) {trans=0.0;break;}
    }
    float alpha=1.0-trans;
    beam*=1.0-fade*alpha;
    if(alpha<1e-5) return sky;
    float d=meanDistance/alpha;
    vec3 air=exp(-vec3(0.0092,0.0128,0.022)*d*env.fog.w);
    vec3 cloud=sum/alpha;
    cloud=mix(sky,cloud,air);
    return mix(sky,cloud,fade*alpha);
}
void main() {
    float lon=(uv.x-0.5)*2.0*pi;
    float colat=uv.y*pi;
    vec3 dir=vec3(sin(lon)*sin(colat),cos(colat),-cos(lon)*sin(colat));
    float mu=clamp(dot(dir,env.sun.xyz),-1.0,1.0);
    vec3 color=env.fog.rgb*0.32;
    float beam=1.0;
    if(dir.y>-0.055) {
        vec3 v=normalize(vec3(dir.x,max(0.0,dir.y),dir.z));
        vec3 air=atmosphere(v,mu);
        vec3 high=cirrus(air,v,mu,beam);
        vec3 sky=march(high,v,mu,beam);
        color=mix(color,sky,smoothstep(-0.055,0.0,dir.y));
    }
    outColor=vec4(max(vec3(0),color),sat(beam));
}

