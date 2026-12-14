#include "valley.hpp"
#include "workers.hpp"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace valley {
namespace {

// The mountain is built at landscape scale rather than attached to the
// sky dome. Its shoulder can catch cloud shadows, occlude the sun, and
// appear at the correct elevation in the lake from any point of view.
struct Stratovolcano {
    vec2 centre{-875.f,-3120.f};
    static constexpr float radius=2600;
    Noise lava,stone,drift;
    explicit Stratovolcano(uint32_t seed)
        : lava(seed+20472),stone(seed+297),drift(seed+7016) {}

    float edifice(vec2 p) const {
        vec2 d=p-centre;
        vec2 broken=d+vec2(lava.fbm(p*0.0029f,5),lava.fbm(p*0.00315f+7.83f,5))*51.f;
        float r=glm::length(broken*vec2(0.962f,1.098f));
        vec2 dir=broken/std::max(1.f,r);
        float rim=133+32.f*stone.fbm(dir*2.7f,4);
        float flow=std::max(0.f,(r-rim)/2250.f);
        // Concave profile with a wind-eroded rim and a collapsed caldera.
        float h=993.f*std::pow(std::max(0.f,1.f-flow),1.62f);
        h-=164.f*glm::smoothstep(0.f,0.912f,std::max(0.f,1.f-r/rim));
        h+=stone.fbm(p*0.0046f,4)*25.2f-34.f*flow;
        float slope=glm::smoothstep(68.f,590.f,r);
        float bowl=1.f-glm::smoothstep(1100.f,2360.f,r);
        float strata=lava.ridges(broken*vec2(0.0022f,0.0032f),6);
        float cliffs=stone.ridges(broken*0.0083f,4);
        vec2 runoff=dir*7.84f+broken*0.00065f;
        // Older lava ribs are broken up by later landslips. Radial ridges
        // only seed the large features. Individual channels follow gravity.
        float ribs=lava.fbm(runoff+vec2(0.36f*cliffs,0.24f*strata),5,0.51f);
        float warped=lava.fbm(broken*0.00167f,5,0.56f);
        float brokenRock=53.f*(strata-0.38f)+28.f*(cliffs-0.42f);
        h+=bowl*((62.f*ribs+83.f*warped)*slope+brokenRock*(0.32f+0.68f*slope));
        // A pair of older subsidiary cones at the base of the massif.
        auto flank=[&](vec2 offset,vec2 span,float height) {
            float t=std::max(0.f,1.f-glm::length((broken-offset)/span));
            return t*t*(3.f-2.f*t)*height;
        };
        h+=flank({1122,276},{827,610},138);
        h+=flank({-945,524},{616,512},112);
        return glm::mix(h,-102.f,glm::smoothstep(2240.f,2560.f,glm::length(d)));
    }

    float talus(const HeightField& massif,vec2 p) const {
        vec2 displacement=vec2(lava.fbm(p*0.019f,4),lava.fbm(p*0.0187f+19.23f,4));
        vec2 q=p+displacement*7.38f;
        float base=massif.at(q);
        float debris=stone.fbm(q*0.055f,3,0.542f);
        float crags=stone.ridges(q*vec2(0.035f,0.0167f),5)-0.42f;
        float intensity=glm::smoothstep(0.f,0.6f,stone.fbm(q*0.0031f,4)+0.28f);
        float fracture=glm::mix(0.49f,1.42f,intensity);
        float tilt=0.039f*base+0.019f*p.x+0.009f*p.y;
        float sheet=2.67f*(glm::smoothstep(0.76f,1.f,glm::fract(tilt))-glm::fract(tilt));
        return base+fracture*(11.85f*crags+3.91f*debris+sheet);
    }

    vec3 snowpack(const HeightField& field,vec3 p,vec3 normal) const {
        vec2 x=xz(p);
        float variation=lava.fbm(x*0.0161f,4,0.52f);
        float weather=drift.fbm(x*0.0064f,5);
        float fresh=drift.fbm(x*0.066f,3);
        // Concavity collects snow. Convex lips and leeward/windward
        // slopes expose the dark basalt at different elevations.
        auto sample=[&](float u,float v) {return field.at(x+vec2(u,v));};
        float hollow=0.25f*(sample(15,0)+sample(-15,0)+sample(0,15)+sample(0,-15))-p.y;
        float shelter=std::clamp(hollow*0.105f,-1.f,1.f);
        float exposure=0.79f*normal.x-0.37f*normal.z;
        float iceHeight=p.y+158.f*weather+53.f*variation+25.f*fresh+99.f*shelter-44.f*exposure;
        float snow=glm::smoothstep(439.f,515.f,iceHeight);
        float stable=normal.y+0.079f*shelter+0.102f*fresh+0.087f*weather;
        float limit=glm::mix(0.84f,0.414f,glm::smoothstep(423.f,919.f,iceHeight));
        float layer=snow*glm::smoothstep(limit-0.045f,limit+0.029f,stable);
        vec3 stoneColor=mixColor(0x292739,0x766a62,0.48f+0.74f*variation+0.28f*fresh);
        float shrubs=(1-glm::smoothstep(150.f,381.f,p.y+102.f*weather))*glm::smoothstep(0.67f,0.91f,normal.y);
        vec3 fall=mixColor(0x16262a,0x485340,0.45f+weather+variation);
        vec3 snowColor=mixColor(0xc8ddf6,0xfffcf6,0.61f+0.29f*weather+0.21f*fresh+0.31f*shelter);
        return glm::mix(glm::mix(stoneColor,fall,shrubs),snowColor,layer);
    }
};
} // namespace

void World::alpine() {
    Stratovolcano mountain(seed);
    vec2 origin=mountain.centre-vec2(mountain.radius);
    vec2 width=vec2(2*mountain.radius);
    unsigned concurrency=interactive?8:1;
    HeightField massif(origin,width,{768,768},[&](vec2 p){return mountain.edifice(p);},concurrency);
    RainErosion weather;
    weather.seed=seed+319;
    weather.droplets=136000;
    weather.lifetime=61;
    weather.capacity=1.47f;
    weather.inertia=0.416f;
    weather.erosion=0.142f;
    massif.rain(weather);
    massif.erode(3,1.13f,0.146f);

    constexpr unsigned resolution=1536;
    HeightField scree(origin,width,{resolution,resolution},[&](vec2 p){return mountain.talus(massif,p);},concurrency);
    scree.erode(1,1.68f,0.165f);
    auto paint=[&](vec3 p,vec3 n) {return mountain.snowpack(scree,p,n);};
    constexpr unsigned step=192,side=resolution/step;
    std::vector<Mesh> tiles(side*side);
    runeal::detail::Workers(concurrency).run(tiles.size(),[&](size_t i) {
        glm::uvec2 start{unsigned(i%side)*step,unsigned(i/side)*step};
        tiles[i]=scree.tile(start,{step,step},paint);
    });
    for(auto& mesh:tiles) {
        if(mesh.bounds.max.y<0) continue;
        scene.add(detail(Model{scene.mesh(std::move(mesh)),snow},Detail::Mountain));
    }
}
} // namespace valley
