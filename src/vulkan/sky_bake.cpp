#include "resources.hpp"
#include "atmosphere_frag.hpp"
#include "weather_comp.hpp"
#include "sky_resolve_comp.hpp"
#include "fullscreen_vert.hpp"
#include <runeal/lighting.hpp>
#include <glm/gtc/packing.hpp>
#include <stdexcept>

namespace runeal {
namespace {
using namespace vk;
constexpr uint32_t resolution=128;
struct Volume {
    Owned<VkDeviceMemory,vkFreeMemory> memory;
    Owned<VkImage,vkDestroyImage> image;
    Owned<VkImageView,vkDestroyImageView> view;
    explicit Volume(const Context& ctx) {
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType=VK_IMAGE_TYPE_3D;
        info.format=ldrFormat;
        info.extent={resolution,resolution,resolution};
        info.mipLevels=info.arrayLayers=1;
        info.samples=VK_SAMPLE_COUNT_1_BIT;
        info.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT;
        VK_CHECK(vkCreateImage(ctx.device,&info,nullptr,image.put(ctx.device)));
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(ctx.device,image,&req);
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.allocationSize=req.size;
        alloc.memoryTypeIndex=ctx.memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VK_CHECK(vkAllocateMemory(ctx.device,&alloc,nullptr,memory.put(ctx.device)));
        VK_CHECK(vkBindImageMemory(ctx.device,image,memory,0));
        VkImageViewCreateInfo data{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        data.image=image;
        data.format=ldrFormat;
        data.viewType=VK_IMAGE_VIEW_TYPE_3D;
        data.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        VK_CHECK(vkCreateImageView(ctx.device,&data,nullptr,view.put(ctx.device)));
    }
};
struct Uniforms {
    vec4 sun,radiance,ambient,zenith,horizon,fog,clouds,weather;
};
} // namespace

Panorama bakeSky(const Environment& env,SkyBake sky,bool validation) {
    if(!sky.height || sky.height>8192 || sky.steps<4 || sky.steps>512 ||
       !(sky.cloudScale>0 && sky.haze>=0 && glm::length(env.sunDirection)>0))
        throw std::invalid_argument("Invalid sky bake settings");
    Size extent{sky.height*2,sky.height};
    Context ctx(RendererConfig{extent,Quality::Ultra,validation},nullptr,Workload::Compute);
    if(extent.width>ctx.properties.limits.maxImageDimension2D)
        throw std::length_error("Sky bake exceeds device limits");
    Volume noise(ctx);
    Texture output,filtered;
    output.create(ctx,extent,hdrFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
    filtered.create(ctx,extent,hdrFormat,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Buffer target;
    target.create(ctx,size_t(extent.width)*extent.height*8,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    Sampler repeat=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_REPEAT);
    DescriptorLayout descriptor;
    DescriptorPool pool;
    PipelineLayout layout;
    constexpr auto storage=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    constexpr auto tex=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    constexpr auto compute=VK_SHADER_STAGE_COMPUTE_BIT;
    constexpr auto fragment=VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutBinding bindings[]={{0,storage,1,compute},{1,tex,1,fragment},
                                             {2,tex,1,compute},{3,storage,1,compute}};
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setInfo.bindingCount=std::size(bindings);setInfo.pBindings=bindings;
    VK_CHECK(vkCreateDescriptorSetLayout(ctx.device,&setInfo,nullptr,descriptor.put(ctx.device)));
    VkDescriptorSetLayout setLayout=descriptor;
    VkPushConstantRange range{fragment,0,sizeof(Uniforms)};
    VkPipelineLayoutCreateInfo pc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pc.setLayoutCount=1;pc.pSetLayouts=&setLayout;
    pc.pushConstantRangeCount=1;pc.pPushConstantRanges=&range;
    VK_CHECK(vkCreatePipelineLayout(ctx.device,&pc,nullptr,layout.put(ctx.device)));
    auto volume=computePipeline(ctx,layout,spv::weather_comp);
    auto resolve=computePipeline(ctx,layout,spv::sky_resolve_comp);
    auto render=pipeline(ctx,layout,spv::fullscreen_vert,spv::atmosphere_frag,hdrFormat,false,false);
    VkDescriptorPoolSize slots[]={{storage,2},{tex,2}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets=1;pi.poolSizeCount=2;pi.pPoolSizes=slots;
    VK_CHECK(vkCreateDescriptorPool(ctx.device,&pi,nullptr,pool.put(ctx.device)));
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&setLayout;
    VkDescriptorSet set{};
    VK_CHECK(vkAllocateDescriptorSets(ctx.device,&ai,&set));
    constexpr auto write=VK_IMAGE_LAYOUT_GENERAL;
    VkDescriptorImageInfo values[]={{VK_NULL_HANDLE,noise.view,write},{repeat,noise.view,sampled},
                                    {repeat,output.view,sampled},{VK_NULL_HANDLE,filtered.view,write}};
    VkWriteDescriptorSet writes[std::size(values)]{};
    for(unsigned i=0;i<std::size(values);i++) {
        auto& w=writes[i];
        w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet=set;w.dstBinding=i;
        w.descriptorType=bindings[i].descriptorType;w.descriptorCount=1;w.pImageInfo=values+i;
    }
    vkUpdateDescriptorSets(ctx.device,std::size(writes),writes,0,nullptr);
    Uniforms info{
        vec4(glm::normalize(env.sunDirection),env.sunRadius),
        vec4(env.sunlight,env.night),
        vec4(env.ambient,env.clouds),
        vec4(env.zenith,env.aurora),
        vec4(env.horizon,env.wind),
        vec4(env.fog,sky.haze),
        vec4(sky.offset,sky.cloudScale,sky.cirrus),
        vec4(sky.time,float(sky.steps),float(extent.width),float(extent.height))
    };
    ctx.immediate([&](VkCommandBuffer cmd){
        transition(cmd,noise.image,VK_IMAGE_LAYOUT_UNDEFINED,write);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,volume);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        vkCmdDispatch(cmd,resolution/4,resolution/4,resolution/4);
        transition(cmd,noise.image,write,sampled);
        beginPass(cmd,&output,nullptr);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,render);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&set,0,nullptr);
        vkCmdPushConstants(cmd,layout,fragment,0,sizeof(info),&info);
        vkCmdDraw(cmd,3,1,0,0);
        endPass(cmd);
        output.set(cmd,sampled);
        filtered.set(cmd,write);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,resolve);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        vkCmdDispatch(cmd,(extent.width+7)/8,(extent.height+7)/8,1);
        filtered.set(cmd,copySrc);
        VkBufferImageCopy region{};
        region.imageExtent={extent.width,extent.height,1};
        region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        vkCmdCopyImageToBuffer(cmd,filtered.image,copySrc,target.handle,1,&region);
    });
    if(ctx.errors) throw std::runtime_error("Vulkan validation failed in sky bake");
    auto* raw=static_cast<uint16_t*>(target.mapped);
    Panorama result{extent.width,extent.height};
    result.pixels.resize(size_t(extent.width)*extent.height);
    result.transmittance.reserve(result.pixels.size());
    for(auto& color:result.pixels) {
        color=vec3(glm::unpackHalf1x16(raw[0]),glm::unpackHalf1x16(raw[1]),glm::unpackHalf1x16(raw[2]));
        result.transmittance.push_back(glm::unpackHalf1x16(raw[3]));
        raw+=4;
    }
    result.validate();
    return result;
}
} // namespace runeal

