// A small image-based lighting example. Everything is made from spheres, rings and a panorama.
#include <runeal/runeal.hpp>
#include <glm/gtc/constants.hpp>
#include <iostream>
#include <stdexcept>

using namespace runeal;
namespace {
constexpr float tau=glm::two_pi<float>();

vec3 twilight(vec3 d) {
    static Noise noise(4);
    vec2 q{d.x+0.37f*d.z,d.y-0.12f*d.z};
    float field=noise.fbm(q*6.f,7)+0.44f;
    float nebula=d.y+0.33f*d.x+0.15f*d.z+0.091f*field;
    float veil=std::exp(-8.2f*std::abs(nebula))*std::max(0.f,field);
    auto lobe=[&](vec3 center,float power) {
        return std::pow(std::max(0.f,glm::dot(glm::normalize(center),d)),power);
    };
    vec3 base=glm::mix(vec3(0.001f,0.005f,0.025f),vec3(0.047f,0.015f,0.125f),
                       std::exp(-4.1f*std::abs(d.y)));
    vec3 rim=vec3(1,0.31f,0.09f)*lobe({-0.62f,0.01f,-1},8);
    base+=veil*glm::mix(vec3(0.12f,0.21f,0.61f),vec3(0.01f,0.82f,0.82f),
                        glm::smoothstep(-0.1f,0.86f,field));
    base+=std::exp(-13.f*std::abs(d.y))*(rim*3.6f+vec3(0.49f,0.207f,0.32f));
    base+=vec3(6.2f,2.02f,0.41f)*lobe({-1,0.65f,1},15);
    base+=vec3(0.28f,2.64f,4.51f)*lobe({0.92f,0.55f,0.07f},21);
    return base;
}

Mesh ring(float radius,float thickness,bool ticks) {
    Geometry g;
    std::vector<vec4> path;
    for(int i=0;i<=192;i++) {
        float angle=tau*i/192;
        vec3 axis{std::cos(angle),std::sin(angle),0};
        path.emplace_back(axis*radius,thickness);
        if(ticks && i<192)
            g.cylinder(axis*radius,axis*(radius-(i%8?0.072f:0.18f)),0.009f,0.007f,vec3(1),6,false);
    }
    g.tube(path,vec3(1),12);
    return g.finish();
}

struct Orrery {
    Scene scene;
    std::array<Entity,5> orbits;
    explicit Orrery(const std::filesystem::path& panorama) {
        scene.sky.panorama=std::make_shared<EnvironmentMap>(
            panorama.empty()?Panorama::generate(512,twilight):Panorama::load(panorama));
        scene.sky.sunDirection={-0.75f,0.32f,-1};
        scene.sky.sunlight={3.1f,1.04f,0.23f};
        scene.sky.ambient={0.07f,0.11f,0.21f};
        scene.sky.fog={0.45f,0.13f,0.157f};
        scene.sky.horizon={0.22f,0.096f,0.11f};
        scene.sky.fogDensity=0.0021f;
        scene.sky.shadowDistance=28;
        scene.sky.shafts=0.034f;
        scene.water.enabled=true;
        scene.water.waves=0.47f;
        scene.water.deep={0.008f,0.04f,0.074f};
        scene.lens={1.12f,0.28f,1.19f,0.51f,1.03f};
        scene.camera={{0,1.62f,12.85f},{0,2.46f,0},{0,1,0},41};

        auto metal=[&](uint32_t hex,float rough,float amount) {
            Material m;
            m.baseColor=vec4(srgb(hex),1); m.metallic=amount; m.roughness=rough;
            return scene.material(m);
        };
        Material radiant;
        radiant.emission={10.3f,4.86f,0.94f};
        auto gold=metal(0xffbc56,0.23f,0.91f),ice=metal(0x9adedc,0.11f,0.8f);
        auto eclipse=metal(0x233a55,0.21f,0.89f),sun=scene.material(radiant);
        Geometry g;
        g.sphere(mat4(1),vec3(1),64,32);
        auto sphere=scene.mesh(g.finish());
        auto hub=scene.create("Axis");
        scene.node(hub).local.position={0,3.52f,0};
        scene.spawn({sphere,eclipse},{{0,0,0},{1,0,0,0},vec3(1.07f)},hub);
        scene.spawn({scene.mesh(ring(1.137f,0.021f,false)),sun},{},hub);

        for(unsigned i=0;i<orbits.size();i++) {
            float r=1.42f+i*0.46f;
            auto id=scene.spawn({scene.mesh(ring(r,i==4?0.033f:0.023f,i==4)),gold},{},hub);
            orbits[i]=id;
            Transform pivot;
            pivot.position.x=r;
            pivot.scale=vec3(i==3?0.385f:0.15f+0.034f*i);
            auto moon=scene.spawn({sphere,i%2?ice:sun},pivot,id);
            if(i%2==0) scene.node(moon).light=Light{{1,0.42f,0.082f},6.8f,4.8f};
            for(unsigned j=1;j<12;j++) {
                float a=tau*j/12;
                pivot.position={r*std::cos(a),r*std::sin(a),0};
                pivot.scale=vec3(j%3?0.047f:0.099f);
                scene.spawn({sphere,i==4 && j%3==0?sun:gold},pivot,id);
            }
        }
        if(panorama.empty()) {
            Random random(12);
            for(int i=0;i<3500;i++) {
                vec3 d=random.direction();
                if(d.y<0) continue;
                float radius=random.range(0.037f,0.18f);
                g.sphere(place(d*135.f,vec3(radius)),vec3(1),5,4);
            }
            Material stars;
            stars.surface=Surface::Unlit;
            stars.baseColor={1.4f,1.87f,2.4f,1};
            scene.add({scene.mesh(g.finish()),scene.material(stars),vec4(1),false});
        }
    }
    void update() {
        constexpr float tilt[]={0.88f,-1.13f,0.64f,1.38f,0.16f};
        for(unsigned i=0;i<orbits.size();i++) {
            float t=float(scene.time)/(3.f+i);
            scene.node(orbits[i]).local.rotation=glm::angleAxis(1.74f*i+t*0.37f,vec3(0,0,1))*
                glm::angleAxis(tilt[i],vec3(1,0,0))*glm::angleAxis(2.27f*i+0.29f+t,vec3(0,0,1));
        }
    }
};
} // namespace

int main(int argc,char** argv) try {
    std::filesystem::path output,sky;
    bool validation=false;
    for(int i=1;i<argc;i++) {
        std::string_view arg=argv[i];
        if(arg=="--validation") validation=true;
        else if(arg=="--sky" && i+1<argc) sky=argv[++i];
        else if(arg=="--output" && i+1<argc) output=argv[++i];
        else {
            std::cout<<"runeal_orbit [--sky panorama.hdr] [--output orbit.png] [--validation]\n";
            return arg=="--help"?0:1;
        }
    }
    Orrery world(sky);
    auto& scene=world.scene;
    RendererConfig config{{1280,720},Quality::High,validation};
    if(!output.empty()) {
        config.renderScale=2;
        Renderer renderer(config);
        Image image;
        world.update();
        renderer.render(scene,&image);
        image.write(output);
        return renderer.validationErrors()?2:0;
    }
    Window window(config.size,"RUNEAL / Orrery    WASD + arrows    Esc to close");
    config.temporalAA=true;
    Renderer renderer(config,&window);
    FlyCamera camera;
    Loop game;
    game.input=[&](const Input& keys,double dt) {
        if(keys.pressed(Key::Escape)) window.close();
        camera.update(scene.camera,keys,float(dt),keys.down(Key::MouseRight));
    };
    game.frame=[&](float){world.update();};
    game.run(window,renderer,scene);
    return renderer.validationErrors()?2:0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
