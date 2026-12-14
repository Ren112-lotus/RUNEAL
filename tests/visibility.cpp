#include "test.hpp"
#include "visibility.hpp"
#include "view_regions.hpp"
#include <algorithm>

using namespace runeal;
using namespace runeal::detail;

namespace {
Views basic() {
    mat4 i(1.f);
    return {{i,i,i,i},{vec3(0,0,1),vec3(0,0,1)},{100,50,18,4},vec2(1),-1.f,1.f,true,Quality::Ultra};
}
Mesh cube(float side) {
    Geometry g;
    g.box(vec3(0),vec3(side),vec3(1));
    return g.finish();
}

void selection() {
    Scene scene;
    auto m=scene.material({});
    auto lowMaterial=scene.material({});
    Model model{scene.mesh(cube(.2f)),m};
    auto coarse=scene.mesh(cube(.16f));
    auto tiny=scene.mesh(cube(.14f));
    auto view=basic();
    auto revision=scene.staticVersion();
    scene.add(model,place({0,0,0.5f}));
    CHECK(revision!=scene.staticVersion());
    revision=scene.staticVersion();
    auto geometry=scene.geometryVersion();
    scene.setRasterLods(model.mesh,{{1.f,{}},{4.f,tiny},{12.f,coarse,lowMaterial}});
    CHECK(revision!=scene.staticVersion() && geometry==scene.geometryVersion());
    THROWS(scene.setRasterLods(model.mesh,{{1.f,{}},{1.f,coarse}}));
    THROWS(scene.setRasterLods(model.mesh,{{0,coarse}}));
    THROWS(scene.setRasterLods(model.mesh,{{3.f,MeshId{1000}}}));
    CHECK(scene.rasterLods(model.mesh).size()==3);
    Visibility pass;
    pass.collect(scene,view,{});
    auto& b=pass.draws.batches;
    CHECK(pass.visible==1);
    CHECK(b[0].at(0).mesh==model.mesh.index);
    CHECK(b[1].at(0).mesh==coarse.index && b[1].at(0).material==lowMaterial.index);
    CHECK(b[2].at(0).mesh==tiny.index);
    CHECK(b[3].empty());
    view.pixels[0]=26.f;
    pass.collect(scene,view,{});
    CHECK(b[0].at(0).mesh==coarse.index);
    scene.setRasterLods(model.mesh,{});
    pass.collect(scene,view,{});
    CHECK(b[0].at(0).mesh==model.mesh.index);
    view.reflected=false;
    view.quality=Quality::Draft;
    pass.collect(scene,view,{});
    CHECK(b[1].empty() && b[3].empty());
    scene.clearStatic();
    pass.collect(scene,view,{});
    CHECK(pass.visible==0 && pass.draws.indices.empty());
}

void windFiltering() {
    Scene s;
    auto mesh=cube(.2f);
    for(auto& v:mesh.vertices) v.detail.y=.04f;
    auto low=s.mesh(mesh);
    Model plant{s.mesh(mesh),s.material({})};
    s.add(plant,place({0,0,.5f}));
    s.setRasterLods(plant.mesh,{{30.f,low,{},true}});
    auto view=basic();
    view.pixels[2]=70;
    Visibility pass;
    pass.collect(s,view,{});
    auto& b=pass.draws.batches;
    CHECK(!b[0].at(0).staticShadow && !b[1].at(0).staticShadow);
    CHECK(!b[2].at(0).staticShadow && b[3].at(0).staticShadow);
    view.cachedShadows=3;
    pass.collect(s,view,{});
    CHECK(b[2].size()==1 && b[3].empty());
    view.wind=.25f;
    pass.collect(s,view,{});
    CHECK(b[2].empty() && b[3].empty());
    // A distance cutoff makes even a sub-texel caster camera-dependent.
    plant.maxDistance=2;
    s.add(plant,place({0,0,.5f}));
    pass.collect(s,view,{});
    CHECK(b[2].at(0).count==1 && b[3].at(0).count==1);
    CHECK(!b[2].at(0).staticShadow);
}

void scrolling() {
    constexpr Size size{256,256};
    mat4 original(1);
    auto translated=[](float x,float y,float z=0) {
        return glm::translate(mat4(1),vec3(x,y,z));
    };
    for(int y:{-64,0,64}) for(int x:{-64,0,64}) {
        auto shift=shadowScroll(original,translated(x/128.f,y/128.f),size);
        CHECK(shift.active()==bool(x || y));
        if(!shift.active()) continue;
        CHECK(int(shift.destination.x)-int(shift.source.x)==x);
        CHECK(int(shift.destination.y)-int(shift.source.y)==y);
        CHECK(shift.source.width==256u-std::abs(x));
        CHECK(shift.source.height==256u-std::abs(y));
        for(unsigned v=0;v<256;v++) for(unsigned u=0;u<256;u++) {
            auto contains=[&](Region r) {
                return u>=r.x && v>=r.y && u<r.x+r.width && v<r.y+r.height;
            };
            CHECK(contains(shift.destination)+contains(shift.exposed[0])+contains(shift.exposed[1])==1);
        }
    }
    CHECK(!shadowScroll(original,translated(.5f,0,.125f),size).active());
    CHECK(!shadowScroll(original,translated(.25f,0),size).active());
    CHECK(!shadowScroll(original,translated(1.5f,0),size).active());
    CHECK(!shadowScroll(original,glm::scale(original,vec3(2,1,1)),size).active());
    Scene s;
    Model fixed{s.mesh(cube(.05f)),s.material({})};
    for(int y=-3;y<=0;y++) for(int x=-3;x<=0;x++)
        s.add(fixed,place({x*.5f+.25f,y*.5f+.25f,.5f}));
    auto view=basic();
    view.clip[2]=translated(.5f,.5f);
    view.scroll[0]=shadowScroll(original,view.clip[2],size);
    Visibility pass;
    pass.collect(s,view,{});
    std::array<uint32_t,2> count{};
    for(auto& batch:pass.draws.batches[2]) {
        CHECK(batch.staticShadow);
        count.at(batch.strip)+=batch.count;
    }
    CHECK(count[0]==4 && count[1]==3);
    view.scroll={};
    pass.collect(s,view,{});
    CHECK(pass.draws.batches[2].at(0).count==16);
}

void shadowReceivers() {
    Scene s;
    Model fixed{s.mesh(cube(.02f)),s.material({})};
    auto view=basic();
    view.sun={1,0,0};
    view.reflected=false;
    view.clip[2]=glm::scale(mat4(1),vec3(.1f,.1f,1));
    view.pixels[2]=200;
    auto offscreen=place({-3.f,0,.5f});
    s.add(fixed,offscreen);
    auto caster=fixed;
    caster.maxDistance=10; // Requires a fresh shadow every frame.
    s.add(caster,offscreen);
    s.add(caster,place({3.f,0,.5f}));
    s.add(caster,place({-1.02f,0,.5f})); // PCF guard
    std::array<Instance,1> moving{{{offscreen,fixed}}};
    Visibility pass;
    auto sees=[&](uint32_t index) {
        for(auto& batch:pass.draws.batches[2]) for(unsigned i=0;i<batch.count;++i)
            if(pass.draws.indices.at(batch.first+i)==index) return true;
        return false;
    };
    pass.collect(s,view,moving);
    CHECK(sees(0) && !sees(1) && sees(2) && sees(3) && !sees(0x80000000u));
    view.reflected=true;
    view.clip[1]=glm::translate(mat4(1),vec3(2.5f,0,0));
    pass.collect(s,view,moving);
    CHECK(sees(0) && sees(1) && sees(2) && sees(3) && sees(0x80000000u));
    view.sun={-1,0,0};
    pass.collect(s,view,moving);
    CHECK(sees(0) && sees(1) && !sees(2) && sees(3) && sees(0x80000000u));
}

void groups() {
    Scene s;
    Model model{s.mesh(cube(.02f)),s.material({})};
    auto v=basic();
    Visibility pass;
    std::vector<Instance> moving,all;
    std::vector<PointLight> lights;
    std::vector<Entity> owners;
    auto e=s.spawn(model,{{0,0,.8f}});
    for(int i=-256;i<=256;i++) s.add(model,place({float(i)/32.f,0,.5f}));
    s.gather(all,lights,&owners);
    CHECK(owners.size()==514 && owners.back()==e);
    s.gatherDynamic(moving,lights,&owners);
    CHECK(moving.size()==1 && owners.size()==1 && owners.front()==e);
    pass.collect(s,v,moving);
    CHECK(pass.visible==66);
    auto first=pass.draws.indices;
    pass.collect(s,v,moving);
    CHECK(first==pass.draws.indices);
    CHECK(std::count(first.begin(),first.end(),0x80000000u)==4);
    v.guard=vec2(1.035f);
    pass.collect(s,v,moving);
    CHECK(pass.visible==68);
    Material m;
    m.blend=true;
    s.update(model.material,m);
    pass.collect(s,v,moving);
    auto& b=pass.draws.batches;
    CHECK(pass.visible==68 && b[2].empty() && b[3].empty());
    CHECK(b[0].size()==1 && b[0].front().blend);
    CHECK(pass.draws.indices.at(b[0].front().first+67)==0x80000000u);
    s.node(e).visible=false;
    s.gatherDynamic(moving,lights);
    pass.collect(s,v,moving);
    CHECK(pass.visible==67);
    m.blend=false;
    s.update(model.material,m);
    pass.collect(s,v,moving);
    CHECK(!b[2].empty() && !b[0].front().blend);
}

void parallelGroups() {
    Scene scene;
    auto material=scene.material({});
    auto low=scene.mesh(cube(.01f));
    constexpr unsigned groups=31,perGroup=583,total=groups*perGroup;
    auto v=basic();
    for(unsigned g=0;g<groups;g++) {
        Model model{scene.mesh(cube(.02f)),material};
        scene.setRasterLods(model.mesh,{{.1f,{}},{1.1f,low}});
        for(unsigned i=0;i<perGroup;i++)
            scene.add(model,place({float(i)/perGroup-.5f,float(g)/groups-.5f,.5f}));
    }
    Visibility pass;
    pass.collect(scene,v,{});
    auto reference=pass.draws.indices;
    for(unsigned frame=0;frame<12;frame++) {
        v.cachedShadows=frame%4;
        v.guard=vec2(1.f+0.01f*frame);
        pass.collect(scene,v,{});
        CHECK(pass.visible==total);
        if(frame%4==0) CHECK(reference==pass.draws.indices);
        for(unsigned p=0;p<4;p++) {
            auto& batches=pass.draws.batches[p];
            if(p==3 || (p==2 && (frame&1))) {
                CHECK(batches.empty());
                continue;
            }
            CHECK(batches.size()==groups);
            std::vector<unsigned> seen(total);
            for(auto& batch:batches) {
                CHECK(batch.staticShadow);
                CHECK((batch.mesh==low.index)==(p!=0));
                CHECK(batch.count==perGroup);
                for(uint32_t i=0;i<batch.count;i++)
                    CHECK(++seen.at(pass.draws.indices.at(batch.first+i))==1);
            }
        }
    }
}

void waterAndLights() {
    Camera camera;
    Water lake;
    camera.position={1,3,1};
    camera.target={1,3,-1};
    Size size{941,509};
    float aspect=float(size.width)/size.height;
    CHECK(reflectionRegion(camera,aspect,lake,size).empty());
    lake.enabled=true;
    auto horizon=reflectionRegion(camera,aspect,lake,size);
    CHECK(horizon.y>200 && horizon.y<254 && horizon.width==size.width);
    camera.target={1,10,0};
    CHECK(reflectionRegion(camera,aspect,lake,size).empty());
    Random random(942);
    for(int test=0;test<21;test++) {
        camera.target={1,random.range(-3,7),-2};
        camera.up={random.range(-1,1),0.57f,random.range(-1,1)};
        lake.waves=random.range(0,3);
        camera.verticalFov=random.range(26,110);
        auto region=reflectionRegion(camera,aspect,lake,size);
        auto crop=region.crop(size);
        auto vp=camera.projection(aspect)*camera.view();
        auto inverse=glm::inverse(vp);
        for(int i=0;i<1024;i++) {
            vec2 uv=random.rectangle({0,0},{1,1});
            vec4 w=inverse*vec4(uv*2.f-1.f,0,1);
            if(w.y/w.w>=camera.position.y) continue;
            CHECK(!region.empty());
            for(float sign:{-1.f,1.f}) {
                vec2 q=glm::clamp(uv+sign*lake.waves*vec2(.8f*.015f,.85f*.032f*1.4f),vec2(0),vec2(1));
                auto c=crop*vec4(q*2.f-1.f,0,1);
                CHECK(std::abs(c.x)<=1.0001f && std::abs(c.y)<=1.0001f);
            }
        }
        std::array<PointLight,24> lights;
        for(auto& light:lights) {
            light.position=camera.position+random.direction()*random.range(0.f,8.f);
            light.light.radius=random.range(.001f,3.2f);
        }
        auto mirror=place({0,0,0},{1,-1,1});
        for(unsigned p=0;p<3;p++) {
            auto matrix=p==1?vp*mirror:vp;
            LightTiles tiles;
            tiles.build(matrix,lights,p==2);
            for(unsigned i=0;i<lights.size();++i) {
                auto& l=lights[i];
                float r=p==2?l.light.radius*1.7f:std::max(.031623f,l.light.radius);
                for(int k=0;k<300;k++) {
                    auto v=matrix*vec4(l.position+random.direction()*r,1);
                    if(v.w<=0) continue;
                    vec2 uv=vec2(v)/v.w*.5f+.5f;
                    if(uv.x<0 || uv.x>=1 || uv.y<0 || uv.y>=1) continue;
                    auto x=unsigned(uv.x*tiles.columns),y=unsigned(uv.y*tiles.rows);
                    CHECK((tiles.masks[y][x]&(1u<<i))!=0);
                }
            }
        }
    }
}
} // namespace

int main() try {
    selection();
    windFiltering();
    scrolling();
    shadowReceivers();
    groups();
    parallelGroups();
    waterAndLights();
    std::cout<<"Visibility tests passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
