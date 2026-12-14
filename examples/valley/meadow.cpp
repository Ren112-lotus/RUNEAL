#include "groundcover.hpp"
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <algorithm>

namespace valley {
namespace {
constexpr float tau=glm::two_pi<float>();
vec3 up(float y) {return {0,y,0};}
vec3 dir(float angle) {return {std::cos(angle),0,std::sin(angle)};}
void blade(Geometry& g,vec3 base,vec3 towards,float height,float width,float bend,vec3 colour) {
    vec3 side(towards.z,0,-towards.x);
    vec3 axis=up(height)+towards*height*0.21f;
    vec3 middle=base+axis*0.59f+towards*(bend*0.21f);
    vec3 tip=base+axis+towards*bend-up(bend*0.31f);
    vec3 n=glm::normalize(up(0.61f)+towards*0.45f);
    auto bottom=vec4(colour*vec3(0.43f,0.56f,0.36f),1);
    auto mid=vec4(colour,1);
    auto peak=vec4(colour*vec3(1.27f,1.14f,0.98f),1);
    auto i=g.vertex({base-side*width,n,{0,0},bottom,{0.4f,0}});
    g.vertex({base+side*width,n,{1,0},bottom,{0.4f,0}});
    g.vertex({middle+side*width*0.67f,n,{1,0.5f},mid,{0.8f,height*0.099f}});
    g.vertex({middle-side*width*0.67f,n,{0,0.5f},mid,{0.8f,height*0.099f}});
    g.vertex({tip,glm::normalize(n+up(0.71f)),{0.5f,1},peak,{1.f,height*0.315f}});
    g.quad(i,i+1,i+2,i+3);
    g.triangle(i+3,i+2,i+4);
}

Model tussock(World& w,Random& r,bool tall) {
    Geometry g;
    int count=tall?29:21;
    Mesh reduced;
    for(int i=0;i<count;i++) {
        vec2 q=r.disk()*(tall?0.24f:0.41f);
        float h=r.range(0.19f,0.42f)*(tall?2.33f:1.f);
        float bend=r.range(0.065f,0.29f);
        float width=r.range(0.018f,0.045f);
        vec3 c=mixColor(0x31572a,0x779035,r.unit());
        vec3 towards=dir(i*2.399963f);
        blade(g,xyz(q,-0.059f),towards,h,width,bend,c);
        if(!tall && i==6) reduced=g.mesh; // Retain the first seven blades for distant patches.
    }
    Model m=w.model(g,w.grass,tall,tall);
    m.maxDistance=tall?83.f:65.f;
    m.minPixelRadius=3.f;
    if(!tall) {
        m.farMesh=w.scene.mesh(std::move(reduced));
        m.lodDistance=26;
    }
    return m;
}

Model flowers(World& w,Random& r,uint32_t light,uint32_t dark,int petals,float size) {
    Geometry g;
    for(int j=0;j<6;j++) {
        vec2 root=r.disk()*0.42f;
        vec3 a=xyz(root,-0.06f);
        float h=r.range(0.32f,0.63f);
        vec2 displacement=r.disk()*0.105f;
        vec3 center=xyz(root+displacement,h);
        vec3 n=glm::normalize(up(1)+xyz(displacement*5.4f,0));
        vec3 x=glm::normalize(glm::cross(n,vec3(0,0,1))),y=glm::cross(n,x);
        float angle=r.range(0,tau);
        float radius=size*r.range(0.075f,0.122f);
        vec3 colA=color(dark),colB=color(light);
        float wind=h*0.157f;
        for(int i=0;i<2;i++) {
            vec3 d=dir(angle+i*tau/4.f);
            auto start=g.vertex({a-d*0.008f,n,{0,0},vec4(color(0x24451e),1),{0.55f,0}});
            g.vertex({a+d*0.008f,n,{1,0},vec4(color(0x24451e),1),{0.55f,0}});
            g.vertex({center+d*0.006f,n,{1,1},vec4(color(0x648523),1),{1,wind}});
            g.vertex({center-d*0.006f,n,{0,1},vec4(color(0x648523),1),{1,wind}});
            g.quad(start,start+1,start+2,start+3);
            blade(g,a+up(0.16f),d,h*0.43f,0.041f,0.12f,color(0x648928));
        }
        auto add=[&](vec3 p,vec3 col) {
            return g.vertex({p,n,{0,0},vec4(col,1),{1,wind}});
        };
        for(int k=0;k<petals;k++) {
            float turn=tau*k/petals+angle;
            vec3 forward=(x*std::cos(turn)+y*std::sin(turn))*radius;
            vec3 side=glm::cross(n,forward)*(petals>6?0.26f:0.42f);
            vec3 end=center+forward+n*radius*r.range(0.06f,0.51f);
            vec3 mid=glm::mix(center,end,0.62f)-n*radius*0.094f;
            auto i=add(center,colA);
            add(mid-side,glm::mix(colA,colB,0.68f));
            add(end-side*0.59f,colB);
            add(end+side*0.59f,colB);
            add(mid+side,glm::mix(colA,colB,0.68f));
            g.triangle(i,i+1,i+4);
            g.quad(i+1,i+2,i+3,i+4);
        }
        uint32_t prev=0;
        auto o=add(center+n*radius*0.28f,color(0xffe262));
        for(int k=0;k<=7;k++) {
            float turn=tau*k/7;
            auto current=add(center+n*radius*0.063f+(std::sin(turn)*x+std::cos(turn)*y)*radius*0.29f,
                          color(0xff940e));
            if(k) g.triangle(o,prev,current);
            prev=current;
        }
    }
    auto model=w.model(g,w.grass,false,false);
    model.maxDistance=51;
    return model;
}

Model lilies(World& w,Random& r) {
    Geometry pads;
    for(int i=0;i<9;i++) {
        float angle=r.range(0,tau);
        float elevation=r.range(0.015f,0.029f);
        vec3 center=xyz(r.disk()*0.74f,elevation);
        vec3 green=mixColor(0x315b2f,0x7b9634,r.unit());
        float size=r.range(0.105f,0.24f);
        auto a=pads.vertex({center,up(1),{0,0},vec4(green*0.69f,1)});
        for(int j=0;j<=14;j++) {
            vec3 p=center+size*dir(angle+tau*j/14.95f)+up(0.012f*r.unit());
            auto b=pads.vertex({p,up(1),{1,1},vec4(green,1)});
            if(j) pads.triangle(a,b,b-1);
        }
        if(i%4) continue;
        for(int j=0;j<12;j++) {
            vec3 d=dir(angle+2.399963f*j), side=glm::cross(d,up(1));
            vec3 tip=center+up(0.117f+j*0.005f)+d*(0.104f-j*0.004f);
            vec3 mid=(center+tip)*0.5f+d*0.027f;
            auto k=pads.vertex({center,up(1),{},vec4(color(0xffbd45),1)});
            pads.vertex({mid-side*0.035f,up(1),{},vec4(color(0xffcae5),1)});
            pads.vertex({tip,up(1),{},vec4(color(0xff69a5),1)});
            pads.vertex({mid+side*0.035f,up(1),{},vec4(color(0xffcae5),1)});
            pads.quad(k,k+1,k+2,k+3);
        }
    }
    auto model=w.model(pads,w.grass,false,false);
    model.maxDistance=42;
    return model;
}
} // namespace

void World::meadow() {
    if(quality==Quality::Ultra) {
        flora::garden::groundcover(*this);
        flora::waterGarden(*this);
        return;
    }
    Random r(seed+7708);
    std::array<Model,4> grasses;
    for(auto& patch:grasses) patch=tussock(*this,r,false);
    auto reed=tussock(*this,r,true);
    std::array<Model,4> wildflowers{
        flowers(*this,r,0xfff6d6,0xffdc77,8,0.79f),
        flowers(*this,r,0xffbe35,0xff6e15,6,0.82f),
        flowers(*this,r,0xcbb4fd,0x6241cd,5,0.94f),
        flowers(*this,r,0xff99bf,0xda0c52,5,0.87f)};
    auto pads=lilies(*this,r);
    for(int i=0;i<28900;i++) {
        vec2 q=i<16600 ? r.rectangle({-17,-7},{14,21}) : r.rectangle({-7,-43},{29,-19});
        vec3 p=shore->surface(q);
        if(p.y< -0.41f || trail(q)<1.33f || glm::length(q-towerCenter)<6.71f) continue;
        auto axis=glm::normalize(bridgeEnd-bridgeStart);
        if(glm::dot(q-bridgeStart,axis)>-0.9f && glm::dot(q-bridgeEnd,axis)<1.f &&
           std::abs(glm::dot(q-bridgeStart,vec2(-axis.y,axis.x)))<2.12f) continue;
        float hue=noise.fbm(q*0.27f,4);
        float density=noise.fbm(q*0.53f,4);
        if(density<-0.35f || shore->normal(q).y<0.55f) continue;
        if(p.y<0.24f && hue<0.11f) continue;
        float size=r.range(0.62f,1.17f);
        float angle=r.range(0,tau);
        bool tall=p.y<0.37f || (density>0.18f && i%19==0);
        auto patch=tall?reed:grasses[r.integer(0,3)];
        patch.tint=vec4(glm::mix(vec3(0.62f,0.81f,0.88f),vec3(1.17f,1.09f,0.89f),
                           saturate(0.47f+hue+r.range(-0.32f,0.32f))),1);
        float boost=glm::smoothstep(0.89f,1.76f,trail(q));
        float height=size*(0.44f+0.34f*boost+0.59f*density);
        if(quality!=Quality::Draft || i%3==1)
            scene.add(patch,place(p,{size,height,size},angle));
        if(!tall && i%16==0 && density>-0.055f) {
            float shade=noise.fbm(q*0.19f+47.8f);
            int group=std::clamp(int((0.5f+shade)*4),0,3);
            scene.add(wildflowers[group],place(p,vec3(size*(1.1f+boost*0.29f)),angle));
        }
    }
    for(int i=0;i<2250;i++) {
        vec2 q=r.rectangle({-13,-4},{11,14});
        float h=shore->at(q);
        if(h< -2.45f || h> -0.72f || noise.fbm(q*0.864f)<0.052f || i%5==0) continue;
        float spread=r.range(0.63f,1.23f);
        scene.add(pads,place(xyz(q,0),vec3(spread),r.range(0,tau)));
    }
    for(int i=0;i<46;i++) {
        auto q=vec2(-1.88f,10.2f)+r.disk()*vec2(2.42f,1.51f);
        vec3 p=shore->surface(q);
        if(p.y<0.19f) continue;
        float size=r.range(0.82f,1.4f);
        float yaw=r.range(0,tau);
        scene.add(wildflowers[r.integer(0,3)],place(p,vec3(size),yaw));
    }
}
} // namespace valley
