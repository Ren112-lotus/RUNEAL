#include "resources.hpp"
#include <runeal/tracing.hpp>
#include "fullscreen_vert.hpp"
#include "develop_frag.hpp"
#include "scatter_frag.hpp"
#include <cmath>
#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace runeal {
Image Film::develop(const Lens& lens,Denoiser method,bool validation) const {
    using namespace vk;
    if(!(lens.exposure>0 && lens.bloom>=0 && lens.saturation>=0 && lens.contrast>0 &&
         lens.vignette>=0 && lens.vignette<=1.f && lens.definition>=0 && lens.definition<=1 &&
         std::abs(lens.shadowLift)<=4 && glm::all(glm::greaterThan(lens.balance,vec3(0))) &&
         glm::all(glm::lessThanEqual(lens.balance,vec3(16))) &&
         std::isfinite(lens.exposure+lens.contrast+lens.bloom+lens.saturation)))
        throw std::invalid_argument("Invalid photo lens");
    auto linear=filter(method);
    Context ctx(RendererConfig{size,Quality::Ultra,validation},nullptr);
    Texture source,output;
    source.create(ctx,size,hdrFormat,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
    // A separate Gaussian pyramid for highlights. Its depth grows with the
    // image so that the physical footprint stays similar at 1080p and 8K.
    struct Pass { Texture *input,*larger,*destination;vec4 params; };
    constexpr int maxLevels=12;
    std::array<Texture,maxLevels> down,up;
    std::vector<Pass> passes;
    Texture* previous=&source;
    if(lens.bloom>0.f) {
        Size extent=size;
        int levels=0;
        while(levels<maxLevels && std::max(extent.width,extent.height)>12) {
            vec4 params{levels==0?0.f:1.f,0,1.f/extent.width,1.f/extent.height};
            extent.width=std::max(1u,(extent.width+1)/2);
            extent.height=std::max(1u,(extent.height+1)/2);
            auto& dest=down[levels++];
            dest.target(ctx,extent,hdrFormat);
            passes.push_back({previous,previous,&dest,params});
            previous=&dest;
        }
        float total=0.f;
        for(int i=levels-1;i>=0;i--) {
            float radius=std::ldexp(1.f,i+1)*1080.f/size.height;
            float weight=std::min(1.f,radius*0.43f)/(1.f+0.036f*radius);
            total+=weight;
            if(i==levels-1) continue;
            auto& dest=up[i];
            dest.target(ctx,down[i].size,hdrFormat);
            vec4 params{2,1.f-weight/total,0.81f/previous->size.width,0.81f/previous->size.height};
            passes.push_back({previous,&down[i],&dest,params});
            previous=&dest;
        }
    }
    passes.push_back({&source,previous,&output,{}});
    output.target(ctx,size,ldrFormat);
    Buffer stage,target;
    stage.create(ctx,linear.size()*sizeof(uint64_t),VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    target.create(ctx,linear.size()*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    for(size_t i=0;i<linear.size();++i) {
        vec4 value(glm::clamp(linear[i],vec3(0),vec3(65504)),1);
        static_cast<uint64_t*>(stage.mapped)[i]=glm::packHalf4x16(value);
    }
    auto clamp=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    DescriptorLayout descriptor;
    DescriptorPool pool;
    PipelineLayout layout;
    struct Settings {vec4 lens,settings,gate,grade;};
    Settings settings{{lens.exposure,lens.bloom,lens.saturation,lens.vignette},
                      {lens.contrast,lens.definition,1.f/size.width,1.f/size.height},
                      {1.f/fullSize().width,1.f/fullSize().height,origin.x,origin.y},
                      {lens.balance,lens.shadowLift}};
    constexpr auto kind=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    constexpr auto fragment=VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutBinding bindings[]={{0,kind,1,fragment},{1,kind,1,fragment}};
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setInfo.bindingCount=2;setInfo.pBindings=bindings;
    VK_CHECK(vkCreateDescriptorSetLayout(ctx.device,&setInfo,nullptr,descriptor.put(ctx.device)));
    VkDescriptorSetLayout setLayout=descriptor;
    VkPushConstantRange range{fragment,0,sizeof(Settings)};
    VkPipelineLayoutCreateInfo pc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pc.setLayoutCount=1;pc.pSetLayouts=&setLayout;
    pc.pushConstantRangeCount=1;pc.pPushConstantRanges=&range;
    VK_CHECK(vkCreatePipelineLayout(ctx.device,&pc,nullptr,layout.put(ctx.device)));
    auto render=pipeline(ctx,layout,spv::fullscreen_vert,spv::develop_frag,ldrFormat,false,false);
    auto scatter=pipeline(ctx,layout,spv::fullscreen_vert,spv::scatter_frag,hdrFormat,false,false);
    uint32_t count=uint32_t(passes.size());
    VkDescriptorPoolSize slot{kind,2*count};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets=count;pi.poolSizeCount=1;pi.pPoolSizes=&slot;
    VK_CHECK(vkCreateDescriptorPool(ctx.device,&pi,nullptr,pool.put(ctx.device)));
    std::vector<VkDescriptorSetLayout> layouts(count,setLayout);
    std::vector<VkDescriptorSet> sets(count);
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool=pool;ai.descriptorSetCount=count;ai.pSetLayouts=layouts.data();
    VK_CHECK(vkAllocateDescriptorSets(ctx.device,&ai,sets.data()));
    for(uint32_t i=0;i<count;i++) {
        auto& pass=passes[i];
        VkDescriptorImageInfo tex[]={{clamp,pass.input->view,sampled},{clamp,pass.larger->view,sampled}};
        VkWriteDescriptorSet writes[2]{};
        for(int k=0;k<2;k++) {
            auto& write=writes[k];
            write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet=sets[i];write.dstBinding=k;write.descriptorType=kind;
            write.descriptorCount=1;write.pImageInfo=tex+k;
        }
        vkUpdateDescriptorSets(ctx.device,2,writes,0,nullptr);
    }
    ctx.immediate([&](VkCommandBuffer cmd) {
        source.set(cmd,copyDst);
        VkBufferImageCopy region{};
        region.imageExtent={size.width,size.height,1};
        region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        vkCmdCopyBufferToImage(cmd,stage.handle,source.image,copyDst,1,&region);
        source.set(cmd,sampled);
        for(uint32_t i=0;i<count;i++) {
            auto& pass=passes[i];
            bool final=i==count-1;
            auto info=final?settings:Settings{pass.params,vec4(0)};
            beginPass(cmd,pass.destination,nullptr);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,final?render:scatter);
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&sets[i],0,nullptr);
            vkCmdPushConstants(cmd,layout,fragment,0,sizeof(info),&info);
            vkCmdDraw(cmd,3,1,0,0);
            endPass(cmd);
            if(!final) pass.destination->set(cmd,sampled);
        }
        output.set(cmd,copySrc);
        vkCmdCopyImageToBuffer(cmd,output.image,copySrc,target.handle,1,&region);
    });
    if(ctx.errors) throw std::runtime_error("Vulkan validation failed during development");
    Image result{size.width,size.height};
    result.rgba.resize(size_t(target.size));
    std::memcpy(result.rgba.data(),target.mapped,result.rgba.size());
    return result;
}
} // namespace runeal

