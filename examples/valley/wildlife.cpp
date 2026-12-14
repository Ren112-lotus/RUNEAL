#include "valley.hpp"

#include <glm/gtc/constants.hpp>
#include <cmath>

namespace valley {
namespace {
constexpr float pi=glm::pi<float>();
constexpr float tau=pi*2;
}

void World::wildlife() {
    swallows();
    Random r(seed+834);
    Geometry g;
    // A folded petal catches light as it turns and settles on the lake.
    vec3 pale=color(0xffd8e1), pink=color(0xfa6f99);
    constexpr int rows=16,cols=12;
    for(int j=0;j<=rows;j++) for(int i=0;i<=cols;i++) {
        float u=i/float(cols), v=j/float(rows), t=2*u-1;
        float notch=0.119f*std::exp(-t*t*40.f);
        float cap=0.51f-0.17f*t*t-notch;
        float width=0.35f*(0.02f+0.98f*std::sin(1.74f*v));
        vec3 p{t*width,glm::mix(-0.51f,cap,v),
               v*(0.098f*t*t+0.061f*t)+0.19f*sq(v-0.36f)};
        vec3 dye=glm::mix(pink,pale,glm::smoothstep(-0.24f,1.f,v));
        float veins=0.965f+0.035f*std::cos(41.f*t);
        uint32_t idx=g.vertex({p,{0,0,1},{u,v},vec4(dye*veins,1)});
        if(i && j) g.quad(idx-cols-2,idx-cols-1,idx,idx-1);
    }
    g.mesh.computeNormals();
    Material tissue;
    tissue.surface=Surface::Blossom;
    tissue.roughness=0.65f;
    auto petal=model(g,scene.material(tissue),true,true);
    if(interactive && quality==Quality::Ultra) {
        auto& source=scene.get(petal.mesh);
        for(int j=0;j<=rows;j+=4) for(int i=0;i<=cols;i+=3) {
            auto v=g.vertex(source.vertices[j*(cols+1)+i]);
            if(j && i) g.quad(v-6,v-5,v,v-1);
        }
        scene.setRasterLods(petal.mesh,{{24,scene.mesh(g.finish())}});
    }
    for(int i=0;i<480;i++) {
        float size=r.range(0.02f,0.064f);
        auto e=scene.spawn(petal);
        scene.node(e).local.scale=vec3(size);
        petals.push_back(e);
    }
    Material glow;
    glow.surface=Surface::Unlit;
    glow.emission={4.26f,4.95f,0.516f};
    g.icosphere(mat4(1),vec3(0.27f,0.34f,0.061f),1);
    auto firefly=model(g,scene.material(glow),false,false);
    for(int i=0;i<178;i++) sparks.push_back(scene.spawn(firefly));
}

void World::animate(double seconds) {
    scene.time=seconds;
    float t=float(seconds);
    float glow=preset==LightPreset::Moon?1.f:preset==LightPreset::Sunset?0.63f:0.05f;
    for(const auto& lamp:lanterns) {
        auto& light=scene.node(lamp.light).light.value();
        light.intensity=glow*(3.9f+0.21f*std::sin(lamp.phase+t*3.6f)+0.11f*std::sin(t*6.2f));
    }
    fly(t);
    Random r(seed+282);
    for(size_t i=0;i<petals.size();i++) {
        auto& transform=scene.node(petals[i]).local;
        float phase=r.range(0,tau);
        float speed=r.range(0.044f,0.089f);
        float u=glm::fract(t*speed+r.unit());
        vec3 origin;
        if(i<245) origin={-9.7f,9.62f,4.76f};
        else if(i<350) origin={0.24f,7.36f,-31.f};
        else if(i<419) origin={21.f,9.5f,-28.f};
        else origin={-6.2f,7.9f,12.5f};
        auto offset=r.disk();
        float theta=phase+t*1.51f;
        vec3 p=origin+xyz(offset*5.7f,-12.f*u);
        p+=vec3(0.68f*std::sin(theta)+u*13.0f,0.31f*std::cos(theta),0.57f*std::cos(theta)+u*1.56f);
        float groundHeight=shore->at(xz(p));
        if(p.y<0.03f && groundHeight<0.f) {
            p.y=0.032f;
            transform.rotation=glm::angleAxis(phase,vec3(0,1,0))*glm::angleAxis(1.57f,vec3(1,0,0));
        } else {
            transform.rotation=glm::angleAxis(theta,vec3(0,1,0))*glm::angleAxis(theta*1.53f,vec3(1,0,0));
        }
        transform.position=p;
        scene.node(petals[i]).visible=p.y>groundHeight;
    }
    for(auto e:sparks) {
        auto& n=scene.node(e);
        n.visible=glow>0.5f;
        float phase=r.range(0,tau);
        vec2 q=r.disk()*vec2(18.4f,22.f)-vec2(0,6);
        q+=vec2(std::cos(t*0.57f+phase),std::sin(t*0.73f+phase))*0.76f;
        float height=r.range(0.46f,2.59f)+std::sin(phase+t*0.83f)*0.34f;
        n.local.position=xyz(q,std::max(0.f,shore->at(q))+height);
        float intensity=0.5f+0.5f*std::sin(t*2.3f+phase);
        n.visible=n.visible && intensity>(preset==LightPreset::Moon?0.18f:0.63f);
        n.local.scale=vec3((0.0019f+sq(intensity)*0.0092f)*glow);
    }
}
} // namespace valley
