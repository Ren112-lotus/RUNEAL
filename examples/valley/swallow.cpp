#include "valley.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace valley {
namespace {
constexpr float tau=glm::two_pi<float>();
vec3 up(float y) {return {0,y,0};}

// Author in centimetres. A forked tail and long pointed primaries give
// these swallows a recognisable silhouette even from the far bank.
struct Swallow {
    Geometry g;
    Random r;
    vec3 blue=color(0x152b48),indigo=color(0x242736),breast=color(0xf9e6c1);
    vec3 rufous=color(0xad4b26);
    explicit Swallow(uint32_t seed):r(seed) {}

    void body() {
        struct Ring {float z,y,width,height;};
        constexpr Ring profile[]={
            {-5.24f,0.92f,0.082f,0.085f},{-4.98f,0.92f,0.85f,0.74f},
            {-4.62f,0.89f,1.25f,1.15f},{-3.91f,0.84f,1.46f,1.4f},
            {-3.37f,0.74f,1.5f,1.47f},{-2.75f,0.48f,1.56f,1.62f},
            {-1.8f,0.21f,1.73f,1.89f},{-0.76f,0.11f,1.87f,1.95f},
            {0.24f,0.12f,1.84f,1.86f},{1.35f,0.15f,1.66f,1.65f},
            {2.5f,0.19f,1.32f,1.31f},{3.54f,0.28f,0.976f,1.043f},
            {4.66f,0.41f,0.762f,0.62f},{5.62f,0.37f,0.45f,0.2f},
            {5.9f,0.36f,0.028f,0.022f}};
        constexpr int around=40;
        for(size_t j=0;j<std::size(profile);j++) for(int i=0;i<around;i++) {
            float t=i/float(around),a=t*tau;
            auto ring=profile[j];
            float f=std::cos(a);
            vec3 off{ring.width*std::sin(a),ring.height*f,0};
            vec3 c=glm::mix(indigo,blue,glm::smoothstep(-0.24f,0.4f,f));
            float band=glm::smoothstep(-2.34f,-1.68f,ring.z);
            float pale=glm::smoothstep(0.08f,0.25f,-f+0.068f*ring.z);
            auto down=glm::mix(indigo,breast,band);
            c=glm::mix(c,down,pale);
            if(ring.z< -2.91f && (f< -0.41f || (ring.z< -4.3f && f>0.46f)))
                c=glm::mix(c,rufous,0.91f);
            c*=r.range(0.88f,1.12f);
            vec3 p=vec3(0,ring.y,ring.z)+off;
            auto k=g.vertex({p,glm::normalize(off),{t,ring.z},vec4(c,1)});
            if(j) {
                unsigned next=i+1==around?k-around+1:k+1;
                g.quad(k-around,k,next,next-around);
            }
        }
        g.mesh.computeNormals();
        // Overlapping contour feathers follow the actual skin, from the
        // gorget to the rump. Bilinear sampling reuses the smoothly varying
        // skin normals so that the feathers sit flush on the curved head.
        auto skin=[&](float row,float col) {
            float y=std::clamp(row,0.15f,float(std::size(profile))-1.19f);
            float x=col-around*std::floor(col/around);
            int i=int(x)%around,j=int(y);
            auto sample=[&](int u,int v) {
                return g.mesh.vertices[(j+v)*around+(i+u)%around];
            };
            auto a=sample(0,0),b=sample(1,0),c=sample(0,1),d=sample(1,1);
            float u=x-std::floor(x),v=y-j;
            Vertex result;
            auto blend=[&](auto attr) {
                return glm::mix(glm::mix(a.*attr,b.*attr,u),glm::mix(c.*attr,d.*attr,u),v);
            };
            result.position=blend(&Vertex::position);
            result.normal=glm::normalize(blend(&Vertex::normal));
            result.color=blend(&Vertex::color);
            return result;
        };
        for(int j=0;j<67;j++) for(int i=0;i<46;i++) {
            float row=0.81f+0.176f*j+r.range(-0.109f,0.084f);
            float col=(i+r.range(-0.43f,0.49f))*around/46.f;
            auto base=skin(row,col);
            float length=r.range(0.50f,0.89f);
            float width=r.range(0.416f,0.697f);
            float slant=r.range(-0.45f,0.44f);
            float lift=r.range(0.011f,0.044f);
            vec3 hue=vec3(base.color)*r.range(0.59f,1.24f);
            if(base.normal.y>0.04f) hue*=glm::mix(vec3(0.72f,1.07f,1.16f),vec3(1.26f,0.94f,1.23f),r.unit());
            for(int a=0;a<=4;a++) for(int b=-1;b<=1;b++) {
                float t=a*0.25f;
                float lobe=0.12f+0.88f*std::sin(t*2.94f);
                auto point=skin(row+t*length,col+t*slant+b*width*lobe);
                float h=lift*t*(b==0?1.31f:0.65f);
                point.position+=point.normal*(h-0.008f);
                vec3 tangent=skin(row+t*length,col+t*slant+0.23f).position-
                             skin(row+t*length,col+t*slant-0.23f).position;
                point.normal=glm::normalize(point.normal+float(b)*tangent*0.872f);
                float dye=(0.51f+0.64f*t)*(b==0?1.17f:0.98f);
                point.color=vec4(glm::mix(hue,vec3(point.color),0.42f)*dye,1);
                auto k=g.vertex(point);
                if(a && b>-1) g.quad(k-4,k-3,k,k-1);
            }
        }
        for(float side:{-1.f,1.f}) {
            auto eye=vec3(side*1.281f,1.07f,-4.29f);
            g.sphere(place(eye,{0.232f,0.283f,0.289f}),color(0x563c2a),18,12);
            g.sphere(place(eye+vec3(side*0.052f,0,-0.022f),vec3(0.242f)),color(0x0b0d10),16,12);
            g.icosphere(place(eye+vec3(side*0.235f,0.1f,-0.14f),vec3(0.037f)),color(0xc9deed),1);
            // Feet fold flush to the belly in flight.
            vec3 foot{side*0.548f,-1.06f,2.27f};
            g.cylinder(foot,foot+vec3(0,0.15f,0.9f),0.128f,0.074f,color(0x4d3430),7);
            for(int j=-1;j<=1;j++)
                g.cylinder(foot+vec3(0,0.15f,0.9f),foot+vec3(j*0.21f,0.27f,1.53f),
                           0.073f,0.027f,color(0x4d3430),6);
        }
        std::array<vec4,4> bill{{{0,0.85f,-4.48f,0.65f},{0,0.85f,-5.09f,0.54f},
                                 {0,0.84f,-5.73f,0.218f},{0,0.758f,-6.16f,0.024f}}};
        Geometry beak;
        beak.tube(bill,color(0x231c19),16);
        for(auto& v:beak.mesh.vertices) v.position.y=0.85f+0.53f*(v.position.y-0.85f);
        beak.mesh.computeNormals();
        g.append(beak.finish(),mat4(1));
    }

    // Split vanes on a cambered shaft, narrower on the leading side.
    void feather(vec3 a,vec3 b,float width,vec3 colour,float bow,float sweep=0,bool spots=false) {
        vec3 delta=b-a;
        vec3 side=glm::normalize(glm::cross(up(1),delta));
        vec3 normal=glm::normalize(glm::cross(delta,side));
        constexpr int rows=12;
        for(int j=0;j<=rows;j++) {
            float t=float(j)/rows;
            float v=std::max(0.f,std::sin(t*glm::pi<float>()));
            float curve=4.f*t*(1-t);
            vec3 middle=a+t*delta+curve*(up(bow)+side*sweep);
            float span=width*(0.042f+std::pow(v,0.518f));
            for(int i=-1;i<=1;i++) {
                float distance=i*span*(i<0?0.59f:1.f);
                vec3 p=middle+distance*side-std::abs(distance)*up(0.225f);
                auto n=glm::normalize(normal+side*(i*0.306f)+delta*((2*t-1)*0.031f));
                vec3 dye=colour*r.range(0.92f,1.083f)*(i==0?1.14f:0.959f);
                if(spots && j>6 && j<10 && i!=1) dye=breast;
                auto k=g.vertex({p,n,{(i+1)*0.5f,t},vec4(dye,1)});
                if(i>-1 && j) g.quad(k-4,k-3,k,k-1);
            }
        }
    }

    void tail() {
        for(float s:{-1.f,1.f}) for(int i=0;i<6;i++) {
            float t=float(i)/5.f;
            vec3 start{s*0.42f*t,0.098f*t,0};
            float length=4.92f+1.94f*t*t+2.53f*std::pow(t,11.f);
            vec3 tip{s*(0.31f+2.58f*t+1.25f*t*t),0.061f*t-0.471f*t*t,length};
            feather(start,tip,0.728f-0.205f*t,indigo,0.243f,-s*0.23f,i>=2 && i<5);
        }
    }
    void shoulder(float s) {
        // Leading edge from the humerus to the carpal joint.
        std::array<vec4,5> edge{{{0,0,0,0.497f},{s*1.4f,0.26f,-0.67f,0.584f},
            {s*3.4f,0.44f,-1.23f,0.519f},{s*5,0.68f,-1.745f,0.414f},
            {s*6.2f,0.68f,-2.2f,0.339f}}};
        g.tube(edge,blue,12);
        for(int i=0;i<11;i++) {
            float t=i/10.f;
            vec3 a{0,0.21f,0.59f*t-0.512f};
            vec3 b{s*(3.17f-1.36f*t),0.54f-0.29f*t,-1.36f+t*4.32f};
            feather(a,b,0.758f,blue*r.range(0.85f,1.27f),0.869f,-0.12f*s);
        }
        for(int layer=0;layer<3;layer++) for(int j=0;j<12;j++) {
            float u=float(j)/11.f;
            vec3 a{s*6.25f*u,0.695f*u+0.13f*layer,-2.2f*u};
            vec3 b{s*(0.36f+7.46f*u),0.42f*u+0.218f*layer,4.19f-0.79f*u};
            vec3 dye=glm::mix(indigo,blue,layer*0.41f)*r.range(0.85f,1.27f);
            feather(a,glm::mix(a,b,1.f-layer*0.287f),0.743f,dye,0.519f,-s*0.18f);
        }
    }
    void hand(float s) {
        for(int j=0;j<11;j++) {
            float t=j*0.1f;
            auto a=vec3(s*2.43f*t,0.23f-0.24f*t,0.36f*t);
            auto tip=vec3(s*(1.1f+8.97f*t),-0.23f-1.41f*t*t,5.58f+1.36f*t+0.63f*std::sin(3.14f*t));
            auto c=glm::mix(indigo,blue,t*0.63f)*r.range(0.84f,1.25f);
            feather(a,tip,0.891f-0.175f*t,c,0.425f,s*0.553f*t);
            auto end=glm::mix(a,tip,0.596f)+up(0.31f);
            feather(a,end,0.843f,c*1.31f,0.495f,s*0.428f*t);
            feather(a,glm::mix(a,end,0.74f)+up(0.287f),0.698f,blue*0.903f,0.461f,s*0.264f*t);
        }
        std::array<vec4,4> edge{{{0,0,0,0.366f},{s*1.57f,0.17f,0,0.36f},
            {s*3.01f,0.17f,0.57f,0.285f},{s*4.53f,0.135f,1.44f,0.14f}}};
        g.tube(edge,blue,12);
        feather(vec3(0),{s*6.5f,-0.04f,2.87f},0.83f,blue,0.594f,s*0.467f);
        for(int j=0;j<8;j++) {
            float t=j/7.f;
            feather({-0.31f*s,0,0},{s*(2.3f+t*2.3f),0.053f,3.11f-1.42f*t},
                    0.593f,blue*r.range(0.78f,1.36f),0.651f,s*0.197f);
        }
    }
};
} // namespace

void World::swallows() {
    Material finish;
    finish.roughness=0.591f;
    finish.metallic=0.146f;
    auto silk=scene.material(finish);
    Swallow plumage(seed+3276);
    plumage.body();
    auto body=detail(model(plumage.g,silk),Detail::Swallow);
    plumage.tail();
    auto tail=detail(model(plumage.g,silk),Detail::Swallow);
    std::array<Model,2> arm,hand;
    for(int side=0;side<2;side++) {
        float s=side?1.f:-1.f;
        plumage.shoulder(s);
        arm[side]=detail(model(plumage.g,silk),Detail::Swallow);
        plumage.hand(s);
        hand[side]=detail(model(plumage.g,silk),Detail::Swallow);
    }

    Random r(seed+13402);
    for(int i=0;i<11;i++) {
        Bird bird;
        bird.body=scene.spawn(body);
        bird.tail=scene.spawn(tail,{{0,0.31f,3.883f}},bird.body);
        for(int side=0;side<2;side++) {
            float s=side?1.f:-1.f;
            bird.shoulder[side]=scene.spawn(arm[side],{{s*1.04f,0.44f,-1.79f}},bird.body);
            bird.wrist[side]=scene.spawn(hand[side],{{s*6.2f,0.68f,-2.2f}},bird.shoulder[side]);
        }
        bird.phase=r.range(0,tau);
        float k=i<7?float(i):float(i-7);
        bird.origin=i<7 ? vec3(-8.85f+k*1.767f,14.16f+std::abs(k-2.9f)*0.59f,-41.75f-k*1.19f)
                        :vec3(-6.91f+k*1.49f,6.57f+0.45f*k,-7.41f-k*0.736f);
        bird.origin+=r.direction()*1.04f;
        birds.push_back(bird);
    }
}

void World::fly(float t) {
    for(const auto& bird:birds) {
        auto& pose=scene.node(bird.body).local;
        float phase=bird.phase;
        float a=0.217f*(t-3.25f)+phase*0.033f;
        float wave=std::sin(t*1.46f+phase);
        float air=t*1.079f+phase;
        float climb=1.12f*std::cos(air);
        vec3 travel{36.f*0.217f*std::cos(a),climb,18.f*0.217f*std::sin(a)};
        pose.position=bird.origin+vec3(36.f*std::sin(a),1.043f*std::sin(air),18.f*(1.f-std::cos(a)));
        float bank=0.49f*wave+0.153f*std::sin(2.26f*t);
        pose.rotation=glm::quatLookAtRH(glm::normalize(travel),vec3(0,1,0))*
                      glm::angleAxis(bank,vec3(0,0,1));
        pose.scale=vec3(0.00987f+0.0007f*std::sin(phase));
        float glide=glm::smoothstep(-0.31f,0.42f,std::sin(t*1.7f+phase));
        float beat=phase+(30.1f+1.47f*std::cos(phase))*t;
        float reach=0.14f+0.76f*glide*std::sin(beat);
        float flex=-0.064f-glide*0.476f*std::cos(beat);
        for(int side=0;side<2;side++) {
            float s=side?1.f:-1.f;
            auto& base=scene.node(bird.shoulder[side]).local;
            base.rotation=glm::angleAxis(s*reach,vec3(0,0,1));
            auto& tip=scene.node(bird.wrist[side]).local;
            float fold=glide*0.36f*glm::smoothstep(-0.02f,1.f,std::cos(beat));
            tip.rotation=glm::angleAxis(s*flex,vec3(0,0,1))*glm::angleAxis(-s*fold,vec3(0,1,0));
        }
        scene.node(bird.tail).local.rotation=glm::angleAxis(-0.16f*bank,vec3(0,1,0))*
                                           glm::angleAxis(0.057f+0.139f*wave,vec3(1,0,0));
    }
}
} // namespace valley

