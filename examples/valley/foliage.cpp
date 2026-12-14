#include "botany.hpp"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace valley::flora {
namespace {
constexpr float tau=glm::two_pi<float>();
vec3 up(float y) {return {0,y,0};}
vec3 azimuth(float a) {return {std::cos(a),0,std::sin(a)};}
vec3 sideOf(vec3 v) {return glm::normalize(glm::cross(std::abs(v.y)>0.967f?vec3(1,0,0):up(1),v));}
struct Foliage {
    Geometry wood,leaves,low;
    Random r;
    vec3 bark;
    explicit Foliage(uint32_t seed):r(seed),bark(color(0x563326)*r.range(0.72f,1.09f)) {}
    void mapleLeaf(vec3 root,vec3 direction,float radius,float freshness) {
        vec3 axis=glm::normalize(direction);
        vec3 x=sideOf(axis);
        vec3 n=glm::cross(axis,x);
        if(n.y<0) {x=-x;n=-n;}
        const float roll=r.range(-0.59f,0.59f);
        n=glm::normalize(n+x*roll);
        x=glm::cross(n,axis);
        vec3 green=glm::mix(vec3(0.38f,0.53f,0.47f),vec3(1.19f,1.28f,0.63f),freshness)*
                    r.range(0.8f,1.15f);
        float bend=r.range(0.19f,0.47f);
        vec3 base=root+axis*(radius*0.45f);
        wood.cylinder(root,base,0.0012f,0.00091f,bark,3,false);
        uint32_t i=leaves.vertex({base,n,{0.5f,0},vec4(green*1.12f,1)});
        auto coarse=low.vertex({base,n,{0.5f,0},vec4(green,1)});
        // Serrate the outer contour around each of seven folded, ribbed lobes.
        for(int l=-3;l<=3;l++) {
            float a=l*0.57f+r.range(-0.08f,0.08f);
            vec3 dir=axis*std::cos(a)+x*std::sin(a);
            vec3 side=glm::cross(n,dir);
            float length=(1.03f-0.057f*l*l)*radius*r.range(0.91f,1.09f);
            float droop=bend+r.range(-0.07f,0.07f);
            auto pt=[&](float t,float v) {
                return base+(t*dir+v*side-n*(t*t*droop+std::abs(v)*0.48f))*length;
            };
            auto make=[&](float t,float v,float shade) {
                vec3 normal=glm::normalize(n+dir*(1.63f*droop*t)+side*(2.3f*v));
                return leaves.vertex({pt(t,v),normal,{v+0.5f,t},vec4(green*shade,1)});
            };
            uint32_t k=make(0.34f,-0.115f,0.72f);
            make(0.57f,-0.153f,0.98f);
            make(0.64f,-0.099f,0.74f);
            make(1.0f,0.0f,1.14f);
            make(0.66f,0.103f,0.91f);
            make(0.54f,0.165f,0.92f);
            make(0.32f,0.108f,0.88f);
            make(0.58f,0,1.08f);
            if(l!=-3) leaves.triangle(i,k-2,k);
            leaves.quad(i,k,k+1,k+7);
            leaves.quad(k+7,k+1,k+2,k+3);
            leaves.quad(k+7,k+3,k+4,k+5);
            leaves.quad(i,k+7,k+5,k+6);
            low.vertex({pt(0.83f,0.0f),glm::normalize(n+dir*0.32f),{(l+3)/6.f,1},vec4(green,1)});
            if(l!=-3) low.triangle(coarse,coarse+l+3,coarse+l+4);
        }
    }
    void maple() {
        const vec3 side=azimuth(r.range(0,tau));
        auto spine=[&](float s) {return up(s*0.77f)+side*std::sin(s*6.f)*0.052f;};
        std::array<vec4,7> path;
        for(int i=0;i<=6;i++) path[i]=vec4(spine(float(i)/6),0.012f-i*0.0014f);
        wood.tube(path,bark,6);
        float angle=r.range(0,tau);
        for(int j=0;j<8;j++) {
            float u=j/7.f;
            auto joint=spine(0.12f+0.85f*u);
            auto out=azimuth(angle+j*2.399963f+r.range(-0.17f,0.17f));
            auto y=glm::cross(up(1),out);
            vec3 tip=joint+out*(r.range(0.21f,0.43f)*(1.05f-0.47f*u))+up(r.range(0.09f,0.31f));
            vec3 bend=up(r.range(-0.058f,0.058f));
            auto mid=glm::mix(joint,tip,0.5f)+bend;
            wood.cylinder(joint,mid,0.0043f,0.003f,bark,4,false);
            wood.cylinder(mid,tip,0.003f,0.0018f,bark,4,false);
            float hue=r.range(0.3f,0.86f);
            for(int i=0;i<6;i++) {
                float t=(i/2+1)/3.f;
                vec3 p=t>0.5f?glm::mix(mid,tip,t*2-1):glm::mix(joint,mid,t*2);
                vec3 d=(i%2?y:-y)*r.range(0.41f,1.25f)+out*0.73f+up(r.range(-0.83f,0.56f));
                mapleLeaf(p,d,r.range(0.059f,0.109f),std::min(hue+t*0.21f,1.f));
            }
        }
    }
    void needleBundle(vec3 point,vec3 axis,float radius,float age) {
        vec3 x=sideOf(axis);
        vec3 y=glm::cross(axis,x);
        auto green=glm::mix(vec3(0.38f,0.53f,0.62f),vec3(1.12f,1.13f,0.81f),age);
        float turn=r.range(0,tau);
        int count=r.integer(33,51);
        for(int i=0;i<count;i++) {
            float a=turn+i*2.399963f;
            vec3 d=std::cos(a)*x+std::sin(a)*y;
            vec3 side=glm::cross(axis,d);
            float t=float(i)/count;
            float length=radius*r.range(0.55f,1.18f);
            vec3 root=point+axis*radius*(t*0.49f-0.25f);
            vec3 tip=root+(axis*(0.3f+t*0.95f)+d*(1.f-0.63f*t))*length;
            vec3 mid=glm::mix(root,tip,0.51f)+d*(0.117f*radius);
            vec3 c=green*r.range(0.61f,1.38f);
            vec3 n=glm::normalize(d+axis*0.45f+up(0.21f));
            vec3 w=side*(length*r.range(0.019f,0.043f));
            auto base=leaves.vertex({root-w*0.67f,n,{0,0},vec4(c*0.51f,1)});
            leaves.vertex({root+w*0.67f,n,{1,0},vec4(c*0.47f,1)});
            leaves.vertex({mid+w,glm::normalize(n+side*0.41f),{1,0.5f},vec4(c,1)});
            leaves.vertex({mid-w,glm::normalize(n-side*0.41f),{0,0.5f},vec4(c,1)});
            leaves.vertex({tip,glm::normalize(n+axis),{0.5f,1},vec4(c*vec3(1.34f,1.28f,0.9f),1)});
            leaves.quad(base,base+1,base+2,base+3);
            leaves.triangle(base+3,base+2,base+4);
        }
        for(int i=0;i<9;i++) {
            float a=turn+i*tau/9.f;
            vec3 d=x*std::cos(a)+y*std::sin(a);
            auto n=glm::normalize(d+axis*0.7f);
            vec3 z=point+axis*radius*1.11f+d*radius*r.range(0.61f,1.05f);
            vec3 w=glm::cross(d,axis)*(0.42f*radius);
            auto k=low.vertex({point-w,n,{0,0},vec4(green*0.58f,1)});
            low.vertex({point+w,n,{1,0},vec4(green*0.63f,1)});
            low.vertex({z,n,{0.5f,1},vec4(green,1)});
            low.triangle(k,k+1,k+2);
        }
    }
    void pine() {
        vec3 pole=azimuth(r.range(0,tau));
        auto spine=[&](float t) {return up(0.87f*t)+pole*(std::sin(4.1f*t)*0.083f);};
        std::array<vec4,7> stem;
        for(int i=0;i<7;i++) stem[i]=vec4(spine(i/6.f),0.016f-0.00174f*i);
        wood.tube(stem,bark,6);
        float roll=r.range(0,tau);
        for(int j=0;j<11;j++) {
            float t=(j+1)/11.f;
            auto out=azimuth(roll+2.399963f*j);
            auto p=spine(t);
            vec3 end=p+out*(r.range(0.135f,0.345f)*(1.f-0.46f*t))+up(r.range(0.08f,0.21f));
            wood.cylinder(p,end,0.006f,0.003f,bark,4,false);
            for(int k=0;k<3;k++) {
                float u=k*0.31f+0.38f;
                vec3 axis=glm::normalize(up(1.13f)+r.direction()+out*0.37f);
                auto start=glm::mix(p,end,u);
                float size=r.range(0.104f,0.161f);
                auto tip=start+axis*(size*0.31f);
                wood.cylinder(start,tip,0.0035f,0.003f,bark,3,false);
                needleBundle(tip,axis,size,r.range(0.21f,0.79f)+u*0.3f);
            }
        }
    }
    Shoot finish(World& w) {
        for(auto g:{&wood,&leaves,&low}) for(auto& v:g->mesh.vertices) {
            v.detail.y=0.057f*glm::clamp(glm::length(v.position)-0.15f,0.f,1.f);
        }
        auto model=w.model(leaves,w.grass);
        model.lodDistance=39.f;
        model.farMesh=w.scene.mesh(low.finish());
        return {w.detail(w.model(wood,w.wood),Detail::Twigs),w.detail(model,Detail::Leaves)};
    }
};
} // namespace

FoliageKit::FoliageKit(World& world,bool evergreen):evergreen(evergreen) {
    for(uint32_t i=0;i<12;i++) {
        Foliage builder(world.seed+911*i+(evergreen?912:25153));
        if(evergreen) builder.pine();
        else builder.maple();
        sprays.push_back(builder.finish(world));
    }
}
void FoliageKit::cluster(std::vector<Instance>& list,vec3 joint,Random& r) const {
    int count=evergreen?r.integer(11,17):r.integer(7,11);
    float angle=r.range(0,tau);
    for(int j=0;j<count;j++) {
        vec3 out=azimuth(angle+j*2.399963f);
        float y=evergreen?r.range(-0.29f,0.45f):r.range(-0.65f,1.1f);
        if(j==0) y=r.range(0.78f,2.1f);
        vec3 d=glm::normalize(out+up(y));
        vec3 x=sideOf(d);
        float scale=r.range(0.77f,1.21f);
        float width=r.range(0.81f,1.19f);
        mat4 pose(vec4(x*width,0),vec4(d*scale,0),vec4(glm::cross(x,d)*width,0),vec4(joint,1));
        auto shoot=sprays[r.integer(0,int(sprays.size())-1)];
        shoot.crown.tint=vec4(glm::mix(vec3(0.89f,0.82f,1),vec3(1.14f,1.26f,0.88f),r.unit()),1);
        list.push_back({pose,shoot.stem});
        list.push_back({pose,shoot.crown});
    }
}
} // namespace valley::flora

