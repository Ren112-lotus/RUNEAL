#pragma once
#include <runeal/runtime.hpp>

namespace runeal::detail {

// The lake samples the mirrored view only along downward primary rays.
// Coordinates here are in pixels of the full reflection attachment.
struct Region {
    uint32_t x=0,y=0,width=0,height=0;
    bool empty() const {return !width || !height;}
    mat4 crop(Size size) const;
    bool operator==(const Region&) const=default;
};
Region reflectionRegion(const Camera& camera,float aspect,const Water& water,Size size);

// When the light moves by whole grid blocks, last frame's depth values
// are still valid in the overlap. At most two disjoint strips remain.
struct ShadowScroll {
    Size size{0,0};
    Region source,destination;
    std::array<Region,2> exposed{};
    bool active() const {return !source.empty();}
    bool operator==(const ShadowScroll&) const=default;
};
ShadowScroll shadowScroll(const mat4& previous,const mat4& current,Size size);

// One bit per light per screen tile. The three maps (view, mirror, lake)
// are tightly packed into std140 uvec4 arrays without per-scalar padding.
struct alignas(16) LightTiles {
    static constexpr unsigned columns=32,rows=18;
    uint32_t masks[rows][columns]{};
    void build(const mat4& clip,std::span<const PointLight> lights,bool lake=false);
};
static_assert(sizeof(LightTiles)==32*18*sizeof(uint32_t));

} // namespace runeal::detail

