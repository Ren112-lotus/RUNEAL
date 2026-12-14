#pragma once
#include "scene.hpp"
#include <functional>

namespace runeal {

// Linear, equirectangular radiance. -Z is at the centre, +Y is the top.
// Radiance .hdr files keep their dynamic range. JPEG and PNG are decoded as sRGB.
struct Panorama {
    uint32_t width{},height{};
    std::vector<vec3> pixels;
    // Optional direct-beam cloud transmittance. The OpenEXR cloud.T layer
    // preserves it independently from sky RGB and display alpha.
    std::vector<float> transmittance;
    static Panorama load(const std::filesystem::path& path);
    static Panorama generate(uint32_t height,const std::function<vec3(vec3 direction)>& radiance);
    void write(const std::filesystem::path& hdr) const;
    void validate() const;
    vec3 sample(vec3 direction) const;
    vec4 sampleSky(vec3 direction) const;
};

struct SkyBake {
    uint32_t height=2048;  // width is twice the height
    uint32_t steps=80;
    vec2 offset{0};        // horizontal origin of weather field, km
    float cloudScale=1;
    float cirrus=0.45f;
    float haze=1;
    float time=0;
};
// Vulkan HDR sky with spherical atmosphere and volumetric clouds. The disc
// stays analytic so that direct lighting can be sampled separately.
Panorama bakeSky(const Environment& env,SkyBake settings={},bool validation=false);

// Immutable, shareable lighting data. Bake during loading, then reuse across scenes.
// The cosine convolution is stored in nine spherical harmonic coefficients.
// Half-float specular mip levels cover perceptual roughness from 0 to 1.
class EnvironmentMap {
public:
    explicit EnvironmentMap(Panorama source,unsigned samples=64);
    // Path tracing directly samples the original radiance, without GGX mip levels.
    static std::shared_ptr<const EnvironmentMap> radiance(Panorama source);
    vec3 diffuse(vec3 normal) const; // irradiance divided by pi, for a white Lambert surface
    uint32_t width() const {return w;}
    uint32_t height() const {return h;}
    uint32_t levels() const {return mips;}
    bool hasTransmittance() const {return weather;}
    std::span<const uint16_t> rgba16f() const {return data;}
    const std::array<vec3,9>& coefficients() const {return sh;}
private:
    EnvironmentMap()=default;
    uint32_t w,h,mips=0;
    bool weather=false;
    std::vector<uint16_t> data;
    std::array<vec3,9> sh{};
};

} // namespace runeal
