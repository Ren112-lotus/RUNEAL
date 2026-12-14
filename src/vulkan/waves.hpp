#pragma once
#include "resources.hpp"
#include "trace/wave_field.hpp"

namespace runeal::vk {

// A set can be retained across frames. Dispatches and mip generation are
// ordered on the command buffer supplied to record().
class WaterPass {
public:
    WaterPass(const Context& context,bool enabled);
    void record(VkCommandBuffer cmd,const Water& water,const Environment& env,double time);
    void alignFloating(const Context& ctx,const Scene& scene,std::span<Instance> objects);
    Texture slopes,irradiance;
private:
    const bool enabled;
    Texture scratch,energy;
    Sampler repeat;
    DescriptorLayout descriptor;
    DescriptorPool pool;
    PipelineLayout layout;
    Pipeline spectrum,focus,resolve;
    VkDescriptorSet set{};
};

} // namespace runeal::vk

