#pragma once
#include <runeal/tracing.hpp>
#include <runeal/lighting.hpp>

namespace runeal::tracing {
constexpr uint32_t maxLights=128;
struct Lamp {vec4 positionRadius,colorPower;};
struct alignas(16) TraceFrame {
    vec4 eye,forward,right,up;
    vec4 sun,sunlight,ambient,zenith,horizon,fog,mist,aerial;
    vec4 water,shallow,deep,panorama,lens;
    glm::uvec4 screen,settings;
    Lamp lights[maxLights];
};
struct alignas(16) RayMaterial {
    vec4 base,emission,params,surface;
    glm::uvec4 maps,extra;
    vec4 optics,extinction;
};
struct Pixel { vec4 color,albedo,normal; };
static_assert(sizeof(Pixel)==48 && sizeof(TraceFrame)==19*16+maxLights*32);
static_assert(sizeof(RayMaterial)==128 && sizeof(Vertex)==56);

void validate(const TraceSettings& cfg);
TraceFrame prepareFrame(const Scene& scene,const TraceSettings& cfg,std::vector<PointLight> lights);
std::vector<Instance> gather(const Scene& scene,std::vector<PointLight>& lights);
std::vector<Vertex> posed(const Scene& scene,const Mesh& mesh,SkinId skin);
std::vector<RayMaterial> materials(const Scene& scene);
Film allocateFilm(Size extent);
Film exposure(const Scene& scene,const TraceSettings& cfg,TraceFrame frame);
} // namespace runeal::tracing

