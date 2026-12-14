#include "test.hpp"
#include <algorithm>
#include <cstdlib>
#include <string_view>

using namespace runeal;
namespace {
uint8_t center(const Image& img,int channel) {
    return img.rgba.at(4*((img.height/2)*img.width+img.width/2)+channel);
}
}
int main(int argc,char** argv) try {
    bool windowed=argc>1 && std::string_view(argv[1])=="--window";
#ifndef _WIN32
    if(windowed && !std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) return 77;
#endif
    bool taa=argc>1 && std::string_view(argv[1])=="--taa";
    RendererConfig config{{320,180},Quality::Balanced,true};
    config.temporalAA=taa;
    config.profiling=true;
    std::unique_ptr<Window> window;
    if(windowed) window=std::make_unique<Window>(config.size,"Runeal Vulkan test");
    Renderer renderer(config,window.get());
    std::cout<<renderer.deviceName()<<'\n';
    Scene s;
    s.camera={{0,1,4},{0,1,0}};
    s.sky.clouds=0;
    s.sky.shafts=0;
    Image frame;
    const Canvas* overlay=nullptr;
    auto render=[&] {
        for(int tries=0;tries<20;tries++) {
            if(window) window->poll();
            if(renderer.render(s,&frame,overlay)) {frame.validate();return;}
        }
        throw std::runtime_error("Could not acquire a frame");
    };
    render();
    CHECK(renderer.stats().visible==0);
    renderer.wait();
    auto timing=renderer.nextTiming();
    CHECK(timing && timing->prepareMs>=0 && timing->recordMs>=0);
    if(timing->hasGpuTimes)
        for(double ms:timing->gpuMs) CHECK(ms>=0 && std::isfinite(ms));
    CHECK(!renderer.nextTiming());
    CHECK(center(frame,2)>80);
    auto initial=frame.rgba;
    s.sky.panorama=std::make_shared<EnvironmentMap>(
        Panorama::generate(32,[](vec3 d){return d.z<0?vec3(4,0.01f,0):vec3(0,2,0);}),16);
    render();
    CHECK(center(frame,0)>230 && center(frame,1)<50);
    s.sky.panoramaRotation=glm::radians(180.f);
    renderer.resetHistory();
    render();
    CHECK(center(frame,1)>220 && center(frame,0)<50);
    s.sky.panorama.reset();
    render();
    CHECK(initial==frame.rgba);
    Geometry g;
    g.box({0,1,0},{1.1f,1.4f,1},{1,1,1});
    Material m;
    m.surface=Surface::Unlit;
    m.albedo=s.texture({2,2,{255,12,4,255,255,12,4,255,255,12,4,255,255,12,4,255}});
    auto id=s.material(m);
    Model model{s.mesh(g.finish()),id};
    Canvas canvas;
    overlay=&canvas;
    canvas.rect({0,0},canvas.size(),{0,0,1,1});
    render();
    CHECK(center(frame,0)<3 && center(frame,2)>251);
    canvas.sprite(id,{500,310},{280,100});
    render();
    CHECK(center(frame,0)>240 && center(frame,2)<15);
    canvas.clear();
    canvas.circle({640,360},56,{0,1,0,1});
    render();
    CHECK(center(frame,0)<3 && center(frame,1)>251);
    overlay=nullptr;
    s.add(model);
    s.add(model,place({100,0,0}));
    render();
    CHECK(renderer.stats().visible==1);
    CHECK(center(frame,0)>160 && center(frame,1)<65);
    CHECK(initial!=frame.rgba);
    m.baseColor={0.02f,0.94f,0.08f,1};
    m.albedo={};
    s.update(id,m);
    s.water.enabled=true;
    render();
    CHECK(center(frame,1)>170 && center(frame,0)<90);
    auto still=frame.rgba;
    render();
    if(taa) {
        CHECK(still!=frame.rgba);
        renderer.resetHistory();
        render();
    }
    CHECK(still==frame.rgba);
    s.time=3.45;
    render();
    CHECK(still!=frame.rgba);
    for(int i=0;i<5;i++) {
        s.time=i;
        renderer.render(s);
    }
    renderer.resize({257,149});
    render();
    if(windowed) {
        for(int i=0;i<5 && frame.width==config.size.width;i++) render();
        CHECK(frame.width!=config.size.width);
        window->fullscreen(true);
        window->poll();
        CHECK(window->fullscreen());
        window->fullscreen(false);
        window->poll();
        CHECK(!window->fullscreen());
        render();
    } else {
        CHECK(frame.width==257 && frame.height==149);
    }
    s.clearStatic();
    s.water.enabled=false;
    render();
    CHECK(renderer.stats().visible==0);
    auto asset=loadGltf(s,std::filesystem::path(RUNEAL_TEST_ASSETS)/"animated.gltf");
    render();
    CHECK(center(frame,0)>170 && center(frame,1)<95);
    auto skinned=frame.rgba;
    asset.animations.front().apply(s,1);
    render();
    CHECK(center(frame,1)>130 && skinned!=frame.rgba);
    s.destroy(asset.root);

    Material clear;
    clear.blend=true;
    clear.surface=Surface::Unlit;
    clear.baseColor={0.04f,0.01f,0.99f,0.35f};
    model.material=s.material(clear);
    s.add(model);
    s.water.enabled=true;
    render();
    CHECK(center(frame,2)>center(frame,0) && center(frame,0)>25);
    if(taa) {
        s.camera.position.x+=8;
        s.camera.target.x+=8;
        render();
        auto teleport=frame.rgba;
        renderer.resetHistory();
        render();
        CHECK(frame.rgba==teleport);
    }
    renderer.wait();
    CHECK(renderer.validationErrors()==0);
    std::cout<<"Rendered, captured, updated, reflected, resized and cleared\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
