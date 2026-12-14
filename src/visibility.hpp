#pragma once
#include <runeal/runtime.hpp>
#include "view_regions.hpp"

namespace runeal::detail {

// View, lake reflection, inner and outer sunlight cascades, in that order.
// Clip matrices exclude TAA jitter. The guard band includes all jitter phases.
struct Views {
    std::array<mat4,4> clip;
    std::array<vec3,2> eyes;
    std::array<float,4> pixels;
    vec2 guard;
    float waterLevel,wind;
    bool reflected;
    Quality quality;
    uint32_t cachedShadows=0;
    float reflectionFootprint=1.f;
    std::array<ShadowScroll,2> scroll{};
    vec3 sun{0};
    bool operator==(const Views&) const=default;
};

struct DrawBatch {
    uint32_t mesh,material,first,count,jointBase;
    bool blend;
    bool staticShadow=false;
    uint32_t strip=0;
};

struct DrawList {
    // Bit 31 selects the dynamic transform table. All views index the same tables.
    std::vector<uint32_t> indices;
    std::array<std::vector<DrawBatch>,4> batches;
    void clear();
};

// Immutable bounds, draw keys and spatial clusters survive across frames.
// Scene nodes, transparent draws and skin palettes are handled separately.
class Visibility {
public:
    Visibility();
    ~Visibility();
    Visibility(const Visibility&)=delete;
    Visibility& operator=(const Visibility&)=delete;
    void collect(const Scene& scene,const Views& views,std::span<const Instance> moving);

    DrawList draws;
    std::vector<mat4> poses;
    uint32_t visible=0;
private:
    struct Cache;
    std::unique_ptr<Cache> cache;
};

} // namespace runeal::detail
