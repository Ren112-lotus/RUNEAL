#pragma once
#include <runeal/scene.hpp>

namespace runeal::tracing {

inline constexpr uint32_t waveResolution=512,waveLevels=10,waveBands=3,focusPlanes=16;

// The CPU reference traverser reads the Vulkan-generated spectral field.
// Both paths use the same periodic trilinear sampling convention.
struct WaveField {
    std::vector<vec4> slopes;
    std::vector<float> irradiance;
    void bake(const Scene& scene,bool validation=false,std::span<Instance> objects={});
    vec4 sample(vec2 uv,unsigned band,float level) const;
    float flux(vec2 uv,unsigned depth) const;
};

} // namespace runeal::tracing

