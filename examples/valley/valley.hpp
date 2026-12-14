#pragma once

#include <runeal/runeal.hpp>
#include <atomic>

namespace valley {
using namespace runeal;

enum class LightPreset { Morning, Noon, Sunset, Moon };
Lens lensFor(LightPreset preset);
constexpr vec2 towerCenter{12,-35};
constexpr vec2 bridgeStart{-11,-3.8f};
constexpr vec2 bridgeEnd{3,-24.0f};
constexpr float towerFloor=1.9f;
constexpr float bridgeBase=1.36f;

inline vec3 xyz(vec2 p,float y) {return {p.x,y,p.y};}
inline vec2 xz(vec3 p) {return {p.x,p.z};}
inline float sq(float v) {return v*v;}
inline float saturate(float v) {return glm::clamp(v,0.f,1.f);}
inline vec3 color(uint32_t hex) {return srgb(hex);}
inline vec3 mixColor(uint32_t a,uint32_t b,float t) {return glm::mix(color(a),color(b),saturate(t));}
inline float bridgeHeight(float t) {return bridgeBase+2.26f*4*t*(1-t);}

struct Lantern { Entity light,glass; float phase; };
struct Bird {
    Entity body,tail;
    std::array<Entity,2> shoulder,wrist;
    float phase;
    vec3 origin;
};
enum class Detail {
    Mountain, Ridge, Cliff, Rock, Pebble, Moss, Building, Bark,
    Forest, Limb, Flowers, Leaves, Twigs, Grass, Herb, Lily, Swallow
};
struct Loading {
    enum Stage { Terrain, Architecture, Trees, Meadow, Geometry, Layers, Finalize };
    std::atomic<Stage> stage{Terrain};
    std::atomic<bool> cancel{false};
    struct Cancelled {};
    void check() const {if(cancel) throw Cancelled{};}
    void begin(Stage s) {check();stage=s;}
};
struct World {
    Scene scene;
    Random random;
    Noise noise;
    uint32_t seed;
    Quality quality;
    MaterialId standard,wood,stone,grass,ground,snow,tiles,metal,gold,lamps,window;
    MaterialId granite,moss;
    std::unique_ptr<HeightField> shore;
    std::unique_ptr<TriangleIndex> shoreRocks;
    std::vector<vec4> forest;
    std::vector<Lantern> lanterns;
    std::vector<Bird> birds;
    std::vector<Entity> petals;
    std::vector<Entity> sparks;
    LightPreset preset=LightPreset::Morning;
    unsigned shot=1;
    enum class Contents { Complete, Sky, Realtime };
    bool interactive=false;
    explicit World(uint32_t seed,Quality quality=Quality::High,Contents contents=Contents::Complete,
                   Loading* progress=nullptr);
    std::vector<std::pair<Model,Detail>> details;
    Model detail(Model model,Detail kind) {
        if(quality==Quality::Ultra) details.emplace_back(model,kind);
        return model;
    }
    bool prepareRaster(const std::filesystem::path& cache={},Loading* progress=nullptr);
    void landscape();
    void alpine();
    void riverStones();
    void gardenPath();
    bool obstructed(vec2 center,float height,float spread) const;
    void architecture();
    void vegetation();
    void meadow();
    void wildlife();
    void swallows();
    void fly(float time);
    void lighting(LightPreset mode);
    void camera(unsigned index,float move=0);
    void film(double time);
    void animate(double time);
    float terrain(vec2 p) const;
    float trail(vec2 p) const;
    float surface(vec2 p) const;
    Model model(Geometry& g,MaterialId material,bool shadow=true,bool reflected=true);
    void add(Geometry& g,MaterialId m,const mat4& matrix=mat4(1),bool shadow=true,bool reflected=true);
    void lantern(vec3 p,float radius=3.5f);
};
} // namespace valley
