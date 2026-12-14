#include "valley.hpp"
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <stdexcept>

namespace valley {
World::World(uint32_t value,Quality level,Contents contents,Loading* progress)
    :random(value),noise(value),seed(value),quality(level) {
    interactive=contents==Contents::Realtime;
    auto make=[&](Surface kind,float roughness,float metal=0.f) {
        Material m;
        m.surface=kind;m.roughness=roughness;m.metallic=metal;
        return scene.material(m);
    };
    standard=make(Surface::Standard,0.77f);
    wood=make(Surface::Wood,0.65f);
    stone=make(Surface::Rock,0.9f);
    grass=make(Surface::Foliage,0.81f);
    ground=make(Surface::Ground,0.87f);
    snow=make(Surface::Snow,0.74f);
    tiles=make(Surface::Tile,0.54f,0.12f);
    metal=make(Surface::Bronze,0.35f,0.75f);
    gold=make(Surface::Bronze,0.265f,0.82f);
    granite=make(Surface::Granite,0.84f);
    moss=make(Surface::Moss,0.90f);
    lamps=make(Surface::Standard,0.67f);
    window=make(Surface::Standard,0.48f);
    if(contents==Contents::Sky) {
        lighting(preset);
        camera(shot);
        return;
    }
    scene.water.enabled=true;
    scene.water.waves=0.73f;
    scene.water.clarity=2.4f;
    scene.water.deep={0.012f,0.129f,0.17f};
    scene.water.shallow={0.13f,0.58f,0.47f};
    scene.water.foam=0.6f;
    if(progress) progress->begin(Loading::Terrain);
    landscape();
    if(progress) progress->begin(Loading::Architecture);
    auto firstBuilding=scene.statics().size();
    architecture();
    if(quality==Quality::Ultra)
        for(auto& obj:scene.statics().subspan(firstBuilding)) detail(obj.model,Detail::Building);
    if(progress) progress->begin(Loading::Trees);
    vegetation();
    if(progress) progress->begin(Loading::Meadow);
    meadow();
    wildlife();
    lighting(preset);
    camera(shot);
    animate(5);
}
Model World::model(Geometry& g,MaterialId material,bool shadow,bool reflected) {
    Model m{scene.mesh(g.finish()),material};
    m.castsShadow=shadow;m.reflected=reflected;
    return m;
}
void World::add(Geometry& g,MaterialId m,const mat4& matrix,bool shadow,bool reflected) {
    if(!g.mesh.indices.empty()) scene.add(model(g,m,shadow,reflected),matrix);
}
void World::lantern(vec3 p,float radius) {
    Entity light=scene.create("Lantern");
    auto& n=scene.node(light);
    n.local.position=p;
    n.light=Light{{1.f,0.38f,0.082f},1.4f,radius};
    lanterns.push_back({light,{},random.range(0,6.28f)});
}
Lens lensFor(LightPreset preset) {
    switch(preset) {
    case LightPreset::Morning: return {0.79f,0.115f,1.17f,0.31f,1.056f};
    case LightPreset::Noon: return {0.82f,0.10f,1.16f,0.28f,1.04f};
    case LightPreset::Sunset: return {0.86f,0.18f,1.07f,0.38f,1.055f};
    case LightPreset::Moon: return {1.08f,0.265f,1.09f,0.42f,1.025f};
    }
    return {};
}
void World::lighting(LightPreset mode) {
    preset=mode;
    auto& s=scene.sky;
    s={};
    s.shadowDistance=130;
    s.fogHeight=68;
    s.sunRadius=0.017f;
    scene.lens=lensFor(mode);
    Material lamp, paper;
    lamp.surface=Surface::Paper;
    paper.surface=Surface::Paper;
    paper.emissive=scene.get(window).emissive;
    lamp.baseColor={1,0.48f,0.115f,1};
    paper.baseColor={1,0.82f,0.57f,1};
    if(mode==LightPreset::Morning) {
        s.sunDirection={-0.92f,0.64f,0.12f};
        s.sunlight={5.3f,4.09f,2.75f};
        s.ambient={0.212f,0.307f,0.47f};
        s.zenith={0.008f,0.156f,0.515f};
        s.horizon={0.71f,0.93f,1.23f};
        s.fog={0.405f,0.6f,0.788f};
        s.fogDensity=0.00345f;
        s.clouds=0.269f;
        s.shafts=0.056f;
        lamp.emission={1.38f,0.376f,0.092f};
        paper.emission={0.28f,0.125f,0.03f};
    } else if(mode==LightPreset::Noon) {
        s.sunDirection={0.46f,0.9f,-0.35f};
        s.sunlight={4.0f,3.85f,3.5f};
        s.ambient={0.29f,0.455f,0.71f};
        s.zenith={0.014f,0.18f,0.62f};
        s.horizon={0.62f,0.93f,1.25f};
        s.fog={0.38f,0.63f,0.94f};
        s.fogDensity=0.0037f;
        s.clouds=0.36f;s.wind=1.25f;
        s.shafts=0.063f;
        lamp.emission={0.67f,0.18f,0.065f};
    } else if(mode==LightPreset::Sunset) {
        s.sunDirection={0.045f,0.193f,-1.f};
        s.sunlight={4.1f,1.48f,0.46f};
        s.ambient={0.23f,0.172f,0.29f};
        s.zenith={0.083f,0.075f,0.24f};
        s.horizon={1.52f,0.51f,0.21f};
        s.fog={0.48f,0.214f,0.233f};
        s.fogDensity=0.0051f;
        s.clouds=0.298f;s.wind=0.58f;
        s.shafts=0.117f;s.sunRadius=0.024f;
        lamp.emission={6.6f,2.54f,0.48f};
        paper.emission={1.53f,0.47f,0.088f};
    } else {
        s.sunDirection={-0.12f,0.298f,-1.f};
        s.sunlight={0.225f,0.39f,0.74f};
        s.ambient={0.043f,0.078f,0.168f};
        s.zenith={0.001f,0.007f,0.047f};
        s.horizon={0.055f,0.147f,0.28f};
        s.fog={0.049f,0.115f,0.225f};
        s.fogDensity=0.0049f;
        s.clouds=0.19f;s.wind=0.37f;
        s.night=1; s.aurora=0.19f;
        s.shafts=0.056f;
        lamp.emission={8.1f,2.74f,0.51f};
        paper.emission={3.5f,0.98f,0.23f};
    }
    if(paper.emissive) paper.emission*=vec3(2.15f,2.33f,2.82f);
    scene.update(lamps,lamp);
    scene.update(window,paper);
}
void World::camera(unsigned index,float move) {
    shot=index;
    Camera& c=scene.camera;
    switch(index) {
    case 1: c={{1.5f+move,4.87f,19.1f-move*0.5f},{-0.6f,6.35f,-14},{0,1,0},43.f}; break;
    case 2: {
        float t=0.097f+move*0.025f;
        c={xyz(glm::mix(bridgeStart,bridgeEnd,t),bridgeHeight(t)+1.78f),
           {6.65f,7.17f,-28.75f},{0,1,0},52.f};
        break;
    }
    case 3: c={{-6.85f+move,2.41f,-16.71f},{-20.5f,4.83f,-46.5f},{0,1,0},37.f}; break;
    case 4: c={{34.2f+move,22.4f,10.8f},{-0.85f,7.8f,-31.f},{0,1,0},44.5f}; break;
    case 5: c={{4.2f,1.41f,-7.6f-move},{12.25f,8.7f,-32.f},{0,1,0},57.f}; break;
    case 6: c={{1.2f+move,2.42f,10.7f},{-0.68f,6.4f,-16},{0,1,0},51.f}; break;
    default: throw std::invalid_argument("View must be between 1 and 6");
    }
    c.nearPlane=0.065f;
    c.farPlane=quality==Quality::Ultra?12000.f:3600.f;
}

float World::surface(vec2 p) const {
    float h=shore->at(p);
    auto span=bridgeEnd-bridgeStart;
    float t=glm::dot(p-bridgeStart,span)/glm::dot(span,span);
    if(t>=0 && t<=1 && glm::length(bridgeStart+span*t-p)<=1.66f)
        h=std::max(h,bridgeHeight(t));
    return h;
}
} // namespace valley
