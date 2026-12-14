#pragma once
#include "resources.hpp"
#include <runeal/tracing.hpp>

namespace runeal::vk {
class WaterPass;
struct RayFunctions {
    explicit RayFunctions(Context& context);
    Context& ctx;
    PFN_vkCreateAccelerationStructureKHR create;
    PFN_vkDestroyAccelerationStructureKHR destroy;
    PFN_vkGetAccelerationStructureBuildSizesKHR sizes;
    PFN_vkGetAccelerationStructureDeviceAddressKHR address;
    PFN_vkCmdBuildAccelerationStructuresKHR build;
    uint32_t scratchAlignment;
};
class Acceleration {
public:
    explicit Acceleration(const RayFunctions& api):api(api) {}
    ~Acceleration();
    Acceleration(const Acceleration&)=delete;
    Acceleration& operator=(const Acceleration&)=delete;
    void build(VkAccelerationStructureTypeKHR type,const VkAccelerationStructureGeometryKHR& geometry,
               uint32_t primitiveCount,Buffer& scratch);
    const RayFunctions& api;
    VkAccelerationStructureKHR handle{};
    VkDeviceAddress address{};
private:
    Buffer backing;
};
// One BLAS per unique geometry / pose pair, one TLAS for all instances.
struct RayScene {
    RayScene(const RayFunctions& api,const Scene& scene,WaterPass& water);
    Buffer vertices,indices,objects,materials;
    std::vector<std::unique_ptr<Acceleration>> bottom;
    Acceleration top;
    std::vector<PointLight> lights;
    TraceProgress stats{};
};

} // namespace runeal::vk
