#include "waves.hpp"
#include "spectrum_comp.hpp"
#include "caustics_comp.hpp"
#include "solar_blur_comp.hpp"
#include "wave_probes_comp.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <glm/gtc/packing.hpp>

namespace runeal::vk {
using namespace tracing;
namespace {
struct Parameters {
    vec4 sun,wind;
    glm::uvec4 settings;
};
constexpr auto general=VK_IMAGE_LAYOUT_GENERAL;
constexpr auto compute=VK_SHADER_STAGE_COMPUTE_BIT;
void fill(VkCommandBuffer cmd,Texture& image,float value) {
    image.set(cmd,copyDst);
    VkImageSubresourceRange range{image.aspect,0,image.levels,0,image.layers};
    VkClearColorValue clear{{value,value,value,value}};
    vkCmdClearColorImage(cmd,image.image,copyDst,&clear,1,&range);
}
} // namespace

WaterPass::WaterPass(const Context& ctx,bool on):enabled(on) {
    constexpr auto usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|
                         VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const uint32_t size=enabled?waveResolution:1;
    Size extent{size,size};
    slopes.create(ctx,extent,hdrFormat,usage,enabled?waveLevels:1,waveBands);
    irradiance.create(ctx,extent,VK_FORMAT_R32_SFLOAT,usage,1,focusPlanes);
    if(!enabled) return;
    scratch.create(ctx,extent,VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,1,waveBands);
    energy.create(ctx,extent,VK_FORMAT_R32_UINT,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,1,focusPlanes);
    repeat=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_REPEAT);
    constexpr auto storage=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    constexpr auto read=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding bindings[]={{0,storage,1,compute},{1,storage,1,compute},{2,read,1,compute},
                                            {3,storage,1,compute},{4,storage,1,compute},
                                            {5,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,compute}};
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setInfo.bindingCount=std::size(bindings);
    setInfo.pBindings=bindings;
    VK_CHECK(vkCreateDescriptorSetLayout(ctx.device,&setInfo,nullptr,descriptor.put(ctx.device)));
    VkDescriptorSetLayout global=descriptor;
    VkPushConstantRange range{compute,0,sizeof(Parameters)};
    VkPipelineLayoutCreateInfo pc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pc.setLayoutCount=1;
    pc.pSetLayouts=&global;
    pc.pushConstantRangeCount=1;
    pc.pPushConstantRanges=&range;
    VK_CHECK(vkCreatePipelineLayout(ctx.device,&pc,nullptr,layout.put(ctx.device)));
    spectrum=computePipeline(ctx,layout,spv::spectrum_comp);
    focus=computePipeline(ctx,layout,spv::caustics_comp);
    resolve=computePipeline(ctx,layout,spv::solar_blur_comp);
    VkDescriptorPoolSize counts[]={{storage,4},{read,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets=1;
    pi.poolSizeCount=std::size(counts);
    pi.pPoolSizes=counts;
    VK_CHECK(vkCreateDescriptorPool(ctx.device,&pi,nullptr,pool.put(ctx.device)));
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool=pool;
    ai.descriptorSetCount=1;
    ai.pSetLayouts=&global;
    VK_CHECK(vkAllocateDescriptorSets(ctx.device,&ai,&set));
    VkDescriptorImageInfo values[]={{VK_NULL_HANDLE,scratch.view,general},
        {VK_NULL_HANDLE,slopes.attachment(),general},{repeat,slopes.view,sampled},
        {VK_NULL_HANDLE,energy.view,general},{VK_NULL_HANDLE,irradiance.view,general}};
    VkWriteDescriptorSet writes[std::size(values)]{};
    for(unsigned i=0;i<std::size(writes);i++) {
        auto& w=writes[i];
        w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet=set;
        w.dstBinding=i;
        w.descriptorType=bindings[i].descriptorType;
        w.descriptorCount=1;
        w.pImageInfo=values+i;
    }
    vkUpdateDescriptorSets(ctx.device,std::size(writes),writes,0,nullptr);
}

void WaterPass::record(VkCommandBuffer cmd,const Water& water,const Environment& env,double time) {
    if(!enabled || !water.enabled || water.waves<=0 || glm::length(water.windVelocity)<0.001f) {
        fill(cmd,slopes,0);
        fill(cmd,irradiance,1);
        slopes.set(cmd,sampled);
        irradiance.set(cmd,sampled);
        return;
    }
    if(!(std::isfinite(time) && glm::length(env.sunDirection)>0 && std::isfinite(glm::length(water.windVelocity))))
        throw std::invalid_argument("Invalid water simulation");
    Parameters push{vec4(glm::normalize(env.sunDirection),env.sunRadius),
                    vec4(water.windVelocity,float(time),water.waves),{water.waveSeed,0,0,0}};
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,spectrum);
    for(unsigned axis=0;axis<2;axis++) {
        scratch.set(cmd,general);
        slopes.set(cmd,general);
        push.settings.y=axis;
        vkCmdPushConstants(cmd,layout,compute,0,sizeof(push),&push);
        vkCmdDispatch(cmd,waveResolution,waveBands,1);
    }
    slopes.mipmaps(cmd);
    if(push.sun.y<=0.f) {
        fill(cmd,irradiance,1);
    } else {
        fill(cmd,energy,0);
        energy.set(cmd,general);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,focus);
        vkCmdDispatch(cmd,waveResolution*3/8,waveResolution*3/8,1);
        energy.set(cmd,general);
        irradiance.set(cmd,general);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,resolve);
        vkCmdDispatch(cmd,waveResolution/8,waveResolution/8,focusPlanes);
    }
    irradiance.set(cmd,sampled);
}
// Only the fitted poses cross the bus. The spectral textures remain on
// the graphics device while the TLAS is prepared for a new exposure.
void WaterPass::alignFloating(const Context& ctx,const Scene& scene,std::span<Instance> objects) {
    if(!enabled || !scene.water.enabled || scene.water.waves<=0) return;
    std::vector<Instance*> anchors;
    for(auto& instance:objects)
        if(instance.model.waterlineRadius>0 && !instance.model.skin) anchors.push_back(&instance);
    if(anchors.empty()) return;
    if(anchors.size()>size_t(ctx.properties.limits.maxComputeWorkGroupCount[0])*64 ||
       anchors.size()>ctx.properties.limits.maxStorageBufferRange/sizeof(vec4))
        throw std::length_error("Too many floating objects");
    Buffer buffer;
    buffer.create(ctx,anchors.size()*sizeof(vec4),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    auto* probes=static_cast<vec4*>(buffer.mapped);
    for(size_t i=0;i<anchors.size();i++) {
        auto center=anchors[i]->world[3];
        probes[i]={center.x,center.z,anchors[i]->model.waterlineRadius,0};
    }
    VkDescriptorBufferInfo info{buffer.handle,0,buffer.size};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet=set;
    w.dstBinding=5;
    w.descriptorCount=1;
    w.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    w.pBufferInfo=&info;
    vkUpdateDescriptorSets(ctx.device,1,&w,0,nullptr);
    auto fit=computePipeline(ctx,layout,spv::wave_probes_comp);
    Parameters push{{},vec4(scene.water.windVelocity,float(scene.time),scene.water.waves),
                     {0,0,0,uint32_t(anchors.size())}};
    ctx.immediate([&](VkCommandBuffer cmd) {
        slopes.set(cmd,sampled);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,fit);
        vkCmdPushConstants(cmd,layout,compute,0,sizeof(push),&push);
        vkCmdDispatch(cmd,(push.settings.w+63u)/64u,1,1);
    });
    for(size_t i=0;i<anchors.size();i++) {
        mat4& pose=anchors[i]->world;
        const vec3 n(probes[i]);
        auto tilt=glm::mat3_cast(glm::normalize(quat(1+n.y,n.z,0.f,-n.x)));
        for(unsigned j=0;j<3;j++) pose[j]=vec4(tilt*vec3(pose[j]),0);
        pose[3].y+=probes[i].w;
    }
}
} // namespace runeal::vk

namespace runeal::tracing {
namespace {
template<class T> T bilinear(const T* pixels,vec2 uv,unsigned width) {
    vec2 p=glm::fract(uv)*float(width)-0.5f;
    vec2 f=glm::fract(p);
    auto cell=glm::ivec2(glm::floor(p));
    auto at=[&](unsigned x,unsigned y) {
        return pixels[((cell.y+y)&(width-1))*width+((cell.x+x)&(width-1))];
    };
    return glm::mix(glm::mix(at(0,0),at(1,0),f.x),glm::mix(at(0,1),at(1,1),f.x),f.y);
}
constexpr size_t offset(unsigned level) {
    constexpr size_t area=waveResolution*waveResolution;
    return (4*area-((4*area)>>(2*level)))*waveBands/3;
}
} // namespace
void WaveField::bake(const Scene& scene,bool validation,std::span<Instance> objects) {
    if(!scene.water.enabled || scene.water.waves<=0) {
        slopes.clear();
        irradiance.clear();
        return;
    }
    using namespace vk;
    constexpr Size extent{waveResolution,waveResolution};
    Context ctx(RendererConfig{extent,Quality::Ultra,validation},nullptr,Workload::Compute);
    WaterPass pass(ctx,true);
    Buffer memory;
    slopes.resize(offset(waveLevels));
    irradiance.resize(size_t(waveResolution)*waveResolution*focusPlanes);
    size_t bytes=slopes.size()*8;
    memory.create(ctx,bytes+irradiance.size()*sizeof(float),VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    ctx.immediate([&](VkCommandBuffer cmd) {
        pass.record(cmd,scene.water,scene.sky,scene.time);
        auto copy=[&](Texture& image,unsigned level,size_t address) {
            VkBufferImageCopy region{};
            region.bufferOffset=address;
            region.imageExtent={waveResolution>>level,waveResolution>>level,1};
            region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level,0,image.layers};
            vkCmdCopyImageToBuffer(cmd,image.image,copySrc,memory.handle,1,&region);
        };
        pass.slopes.set(cmd,copySrc);
        pass.irradiance.set(cmd,copySrc);
        for(unsigned i=0;i<waveLevels;i++) copy(pass.slopes,i,offset(i)*8);
        copy(pass.irradiance,0,bytes);
    });
    pass.alignFloating(ctx,scene,objects);
    if(ctx.errors) throw std::runtime_error("Vulkan validation failed in wave simulation");
    auto* raw=static_cast<const uint16_t*>(memory.mapped);
    for(auto& v:slopes) {
        v=vec4(glm::unpackHalf1x16(raw[0]),glm::unpackHalf1x16(raw[1]),
               glm::unpackHalf1x16(raw[2]),glm::unpackHalf1x16(raw[3]));
        raw+=4;
    }
    std::memcpy(irradiance.data(),raw,irradiance.size()*sizeof(float));
}
vec4 WaveField::sample(vec2 uv,unsigned band,float level) const {
    if(slopes.empty()) return vec4(0);
    float mip=std::clamp(level,0.f,float(waveLevels-1));
    auto read=[&](unsigned m) {
        unsigned size=waveResolution>>m;
        return bilinear(slopes.data()+offset(m)+size*size*band,uv,size);
    };
    unsigned first=unsigned(mip);
    vec4 a=read(first);
    return first+1==waveLevels || mip==first?a:glm::mix(a,read(first+1),mip-first);
}
float WaveField::flux(vec2 uv,unsigned layer) const {
    if(irradiance.empty()) return 1;
    return bilinear(irradiance.data()+size_t(layer)*waveResolution*waveResolution,uv,waveResolution);
}
} // namespace runeal::tracing

