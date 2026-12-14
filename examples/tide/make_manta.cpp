// Optional asset authoring example. Rebuild the included GLB using only Runeal.
#include <runeal/runeal.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace runeal;
namespace {
constexpr float tau=glm::two_pi<float>();
constexpr float radius=5;
constexpr int spanJoints=6,tailJoints=7;
constexpr float duration=4.4f;

struct Manta {
    Scene scene;
    Animation swim{"Current",duration,{}};
    SkinId skin;
    Geometry body,pearl,ink,gold,bioluminescence,fire,tail,tailLight;
    Manta() {
        skeleton();
        wings();
        markings();
        head();
        ribbons();
        part(body,"Indigo silk",0xffffff,0.42f,0.17f);
        part(pearl,"Porcelain",0xeef7e8,0.31f,0.13f);
        part(gold,"Sun edge",0xffb65a,0.33f,0.66f);
        part(ink,"Eyes and gills",0x061237,0.14f,0.4f);
        part(bioluminescence,"Luminous spots",0x4aeaff,0.27f,0.1f,{0.061f,1.38f,1.92f});
        part(fire,"Sun flecks",0xffefc2,0.28f,0.17f,{2.12f,0.77f,0.16f});
        part(tail,"Streamers",0x168ba5,0.34f,0.38f,{},true);
        part(tailLight,"Tail glints",0x7cf8cd,0.28f,0.1f,{0.21f,1.64f,1.73f},true);
    }
    void skeleton() {
        Skin rig;
        auto spine=scene.create("Spine");
        rig.joints.push_back(spine);
        rig.inverseBind.push_back(mat4(1));
        auto chain=[&](int count,int sign) {
            bool trailing=sign==0;
            Entity parent=spine;
            vec3 previous(0);
            for(int i=1;i<=count;i++) {
                auto bone=scene.create((trailing?"Tail ":sign>0?"Starboard ":"Port ")+std::to_string(i),parent);
                vec3 origin=trailing?vec3(0,0,i):vec3(sign*i*0.77f,0,0);
                scene.node(bone).local.position=origin-previous;
                rig.joints.push_back(bone);
                rig.inverseBind.push_back(place(-origin));
                previous=origin;
                parent=bone;
                Track rotation;
                rotation.target=bone;
                rotation.channel=Channel::Rotation;
                for(int k=0;k<=48;k++) {
                    float a=(k%48)*tau/48;
                    quat q;
                    if(trailing) {
                        float phase=a-0.58f*i;
                        q=glm::angleAxis(0.139f*std::sin(phase),vec3(0,1,0))*
                          glm::angleAxis(0.107f*std::cos(phase+0.4f),vec3(1,0,0));
                    } else {
                        // A travelling wave from the shoulder to the wingtip.
                        float phase=a-0.49f*i;
                        float flex=0.034f+std::sin(phase)*(i==1?0.257f:0.188f);
                        q=glm::angleAxis(flex*sign,vec3(0,0,1))*
                          glm::angleAxis(0.034f*std::cos(phase),vec3(1,0,0));
                    }
                    rotation.times.push_back(duration*k/48);
                    rotation.values.emplace_back(q.x,q.y,q.z,q.w);
                }
                swim.tracks.push_back(std::move(rotation));
            }
        };
        chain(spanJoints,-1);
        chain(spanJoints,1);
        chain(tailJoints,0);
        skin=scene.skin(std::move(rig));
    }
    void part(Geometry& g,std::string name,uint32_t hex,float rough,float metal,vec3 glow={},bool trailing=false) {
        Material m;
        m.baseColor=vec4(srgb(hex),1);
        m.roughness=rough;
        m.metallic=metal;
        m.emission=glow;
        auto mesh=g.finish();
        for(auto& v:mesh.vertices) {
            float coord=trailing?v.position.z:std::abs(v.position.x)/0.77f;
            int count=trailing?tailJoints:spanJoints;
            int offset=trailing?2*spanJoints:v.position.x<0?0:spanJoints;
            coord=std::clamp(coord,0.f,float(count));
            int i=int(coord);
            float fraction=coord-i;
            int a=i?offset+i:0,b=offset+std::min(i+1,count);
            mesh.influences.push_back({{a,b,0,0},{1-fraction,fraction,0,0}});
        }
        Model model{scene.mesh(std::move(mesh)),scene.material(m)};
        model.skin=skin;
        auto entity=scene.spawn(model);
        scene.node(entity).name=std::move(name);
    }
    // The chord narrows smoothly outwards. Both surfaces meet on the leading
    // and trailing edges. A little camber keeps the tips lifted in the bind pose.
    static vec3 wing(float x,float u,float sign=1) {
        float s=std::clamp(std::abs(x)/radius,0.f,1.f);
        float front=-1.98f+2.66f*std::pow(s,1.65f);
        float width=0.034f+std::pow(1-s,0.69f)*(2.24f+2.08f*std::exp(-5.6f*s))-
                    0.16f*std::sin(s*tau*2.0f)*std::sin(s*tau*0.5f);
        float z=front+width*u;
        float thickness=(0.497f*std::exp(-4.2f*s)+0.103f)*std::pow(1-s,0.32f);
        float camber=0.18f*std::sin(s*tau*0.63f)+0.29f*std::pow(s,5.f)
                    +s*(1-s)*(0.25f-u)*0.93f;
        float profile=std::sqrt(std::max(0.f,u*(1-u)*4));
        return {x,camber+sign*thickness*profile,z};
    }
    void wings() {
        constexpr int nx=104,nu=28;
        for(float sign:{-1.f,1.f}) {
            for(int i=0;i<=nx;i++) for(int j=0;j<=nu;j++) {
                float x=radius*(float(i)*2/nx-1);
                float u=0.5f-0.5f*std::cos(tau*0.5f*j/nu);
                vec3 pos=wing(x,u,sign);
                vec3 du=wing(x,u+0.001f,sign)-wing(x,u-0.001f,sign);
                vec3 dx=wing(x+0.001f,u,sign)-wing(x-0.001f,u,sign);
                vec3 n=glm::normalize(glm::cross(du,dx))*sign;
                float s=std::abs(x)/radius;
                float ripples=std::sin(35*s+8*u)*std::sin(37*u-12*s);
                float blue=glm::smoothstep(0.f,1.1f,0.29f+s*0.54f-u*0.17f+ripples*0.102f);
                vec3 color=sign>0?glm::mix(srgb(0x081637),srgb(0x10b7bc),blue):
                                  glm::mix(srgb(0xe8f7ed),srgb(0x26adc9),s*s);
                if(sign>0) color+=srgb(0x267ba6)*glm::smoothstep(0.60f,0.90f,u);
                auto index=body.vertex({pos,n,{float(i)/nx,u},vec4(color,1)});
                if(i&&j) {
                    auto a=index-nu-2,b=index-nu-1;
                    if(sign>0) body.quad(a,b,index,index-1);
                    else body.quad(a,index-1,index,b);
                }
            }
        }
    }
    static void bead(Geometry& g,vec3 p,vec3 size) {
        g.sphere(place(p,size),vec3(1),7,4);
    }
    void markings() {
        Random r(731);
        for(float side:{-1.f,1.f}) {
            for(float chord:{0.f,0.99f}) {
                std::vector<vec4> edge;
                for(int i=0;i<=68;i++) {
                    float t=i/68.f;
                    auto p=wing(side*radius*t,chord);
                    edge.emplace_back(p,(1-t*0.71f)*(chord==0?0.042f:0.025f));
                }
                gold.tube(edge,vec3(1),7);
            }
            for(int band=0;band<3;band++) {
                std::vector<vec4> detail;
                for(int j=0;j<=45;j++) {
                    float t=float(j)/45;
                    float x=side*(0.35f+t*(4.48f-band*0.64f));
                    float u=0.062f+band*0.112f+0.49f*std::pow(1-t,2.f);
                    detail.emplace_back(wing(x,u)+vec3(0,0.007f,0),0.004f+0.012f*std::sin(3.14f*t));
                }
                (band==1?gold:bioluminescence).tube(detail,vec3(1),5);
            }
            for(int i=0;i<56;i++) {
                float x=side*r.range(0.45f,4.59f);
                float u=r.range(0.31f,0.918f);
                vec3 p=wing(x,u);
                float size=r.range(0.012f,0.065f);
                bead(i%5?bioluminescence:fire,p,{size,size*0.74f,size*1.45f});
            }
            for(int i=0;i<5;i++) {
                std::vector<vec4> gill;
                for(int j=0;j<=10;j++) {
                    float t=j/10.f;
                    auto p=wing(side*(0.22f+0.83f*t),0.225f+i*0.054f+0.083f*t*t,-1);
                    gill.emplace_back(p,0.008f+0.022f*std::sin(t*tau*0.5f));
                }
                ink.tube(gill,vec3(1),6);
            }
        }
    }
    void head() {
        for(float side:{-1.f,1.f}) {
            vec3 eye=wing(side*0.795f,0.07f);
            bead(ink,eye,{0.139f,0.13f,0.201f});
            bead(fire,eye+vec3(side*0.083f,0.06f,-0.099f),vec3(0.07f));
            std::vector<vec4> horn;
            for(int i=0;i<=16;i++) {
                float u=i/16.f;
                vec3 p{side*(0.58f+0.34f*std::sin(2.1f*u)),0.29f*u*u,-1.61f-u};
                horn.emplace_back(p,0.216f*(1-u*0.94f));
            }
            pearl.tube(horn,vec3(1),10);
            bead(fire,vec3(horn.back()),vec3(0.041f));
        }
        for(int i=0;i<10;i++) {
            float u=0.132f+i*0.078f;
            bead(gold,wing(0,u),{0.081f,0.054f,0.126f});
        }
    }
    void ribbons() {
        for(float side:{-1.f,0.f,1.f}) {
            std::vector<vec4> line;
            for(int i=0;i<=56;i++) {
                float s=i/56.f;
                vec3 p(side*(0.18f+s*0.42f),0.23f*std::sin(s*5.4f+side)*s,
                       1.3f+(side==0?6.2f:4.7f)*s);
                line.emplace_back(p,(side==0?0.13f:0.065f)*(1.02f-s));
                if(i>15 && i%7==0) bead(tailLight,p,vec3(0.079f-0.043f*s));
            }
            tail.tube(line,vec3(1),8);
        }
    }
};
} // namespace
int main(int argc,char** argv) try {
    if(argc!=2) throw std::invalid_argument("Usage: runeal_bake_manta output.glb");
    Manta ray;
    saveGlb(ray.scene,argv[1],{{},{ray.swim}});
    Scene loaded;
    auto asset=loadGltf(loaded,argv[1]);
    asset.animations.at(0).apply(loaded,1);
    std::cout<<loaded.meshes().size()<<" meshes, "<<asset.animations[0].tracks.size()<<" tracks\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
