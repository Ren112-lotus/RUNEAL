#include "test.hpp"
#include <algorithm>

using namespace runeal;
int main() try {
    RendererConfig cfg{{256,144},Quality::High,true};
    cfg.profiling=true;
    Renderer renderer(cfg);
    Scene scene;
    scene.sky.shafts=0;
    scene.sky.clouds=0;
    scene.camera={{0,1.4f,4.f},{0,1,0}};
    Geometry g;
    g.box({0,0,0},{1,1,1},vec3(1));
    auto solid=scene.mesh(g.finish());
    auto paint=scene.material({});
    for(int i=0;i<132;i++) {
        auto p=vec3((i%12)-5.f,-0.5f,-float(i/12));
        scene.add(Model{solid,paint},place(p));
    }
    auto block=scene.spawn({solid,paint},{{0,0.5f,0}});
    scene.add({solid,paint},place({-1.3f,1,0}));
    Material cutout;
    cutout.albedo=scene.texture({2,2,{255,0,0,255,0,0,0,0,0,0,0,0,0,255,0,255}});
    cutout.alphaCutoff=0.54f;
    Model leaf{solid,scene.material(cutout)};
    scene.add(leaf,place({1.45f,1.12f,-1.2f}));
    scene.water.enabled=true;
    scene.water.level=-0.3f;

    auto render=[&] {
        Image image;
        CHECK(renderer.render(scene,&image));
        return image.rgba;
    };
    auto first=render();
    auto shadow=[&] {return renderer.stats().passTriangles[2]+renderer.stats().passTriangles[3];};
    uint64_t full=shadow();
    CHECK(full>200);
    CHECK(render()==first);
    CHECK(shadow()==24);
    scene.node(block).local.position.x+=0.55f;
    CHECK(render()!=first);
    CHECK(shadow()==24);
    scene.node(block).visible=false;
    render();
    CHECK(shadow()==0);
    scene.sky.sunDirection={0.3f,1.f,0.41f};
    auto changed=render();
    CHECK(shadow()>200);
    CHECK(render()==changed);
    CHECK(shadow()==0);
    cutout.alphaCutoff=0.91f;
    scene.update(leaf.material,cutout);
    render();
    CHECK(shadow()>200);
    scene.clearStatic();
    render();
    CHECK(shadow()==0 && renderer.stats().visible==0);

    // Same transformed, tinted instances, first with one material shared by
    // three distinct index ranges, then with a separate material per range.
    // The latter exercises the direct fallback even on multi-draw hardware.
    auto middle=scene.mesh(scene.get(solid));
    auto right=scene.mesh(scene.get(solid));
    auto arrange=[&](bool share) {
        scene.clearStatic();
        for(unsigned i=0;i<3;i++) {
            auto mesh=std::array{solid,middle,right}[i];
            Model model{mesh,share?paint:scene.material({})};
            model.tint=vec4(vec3(.1f),1.f);
            model.tint[i]=1;
            scene.add(model,place({float(i)*1.29f-1.29f,.85f,.1f}));
        }
    };
    arrange(true);
    auto grouped=render();
    auto calls=renderer.stats().drawCalls;
    CHECK(renderer.stats().visible==3);
    arrange(false);
    CHECK(render()==grouped);
    CHECK(renderer.stats().drawCalls>=calls);

    // Move over two edges of the light-space grid. Compare with a complete
    // redraw forced by a material version change at the same camera.
    scene.clearStatic();
    scene.water.enabled=false;
    scene.camera={{0,2,4},{0,0,-1}};
    scene.sky.sunDirection={0,1,0};
    scene.sky.shadowDistance=28;
    for(int z=-18;z<8;++z) for(int x=-14;x<14;++x) {
        scene.add({solid,paint},place({x,-.5f,z}));
        if((x*7+z)%5==0)
            scene.add({solid,paint},place({x,.32f,z},{.43f,.71f,.39f}));
    }
    render();
    scene.camera.position+=vec3(1.85f,0,-1.85f);
    scene.camera.target+=vec3(1.85f,0,-1.85f);
    auto shifted=render();
    auto partial=shadow();
    CHECK(render()==shifted);
    CHECK(shadow()==0);
    scene.update(paint,scene.get(paint));
    auto fullImage=render();
    CHECK(partial>0 && partial<shadow());
    // Translating the floating point clip matrix can change coverage at
    // isolated subpixel boundaries. A missing strip would affect many pixels.
    uint64_t error=0;
    for(size_t i=0;i<shifted.size();i++)
        error+=std::abs(int(shifted[i])-int(fullImage[i]));
    CHECK(error<shifted.size()/32);
    renderer.wait();
    unsigned samples=0;
    while(renderer.nextTiming()) ++samples;
    CHECK(samples==14);
    CHECK(renderer.validationErrors()==0);
    std::cout<<"Shadow layer and coverage tests passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
