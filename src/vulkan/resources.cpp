#include "resources.hpp"
#include <runeal/lighting.hpp>

#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace runeal::vk {
void Buffer::reset() {
    if(mapped) vkUnmapMemory(device,memory);
    if(handle) vkDestroyBuffer(device,handle,nullptr);
    if(memory) vkFreeMemory(device,memory,nullptr);
    mapped=nullptr; handle=VK_NULL_HANDLE; memory=VK_NULL_HANDLE; size=0;
}
VkDeviceAddress Buffer::address() const {
    VkBufferDeviceAddressInfo info{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
    info.buffer=handle;
    return vkGetBufferDeviceAddress(device,&info);
}
void Buffer::create(const Context& ctx,VkDeviceSize n,VkBufferUsageFlags usage,bool host) {
    reset();
    device=ctx.device;
    size=std::max<VkDeviceSize>(n,16);
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size=size; info.usage=usage; info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    VK_CHECK(vkCreateBuffer(device,&info,nullptr,&handle));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device,handle,&req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    VkMemoryAllocateFlagsInfo flags{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
    if(usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
        flags.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        alloc.pNext=&flags;
    }
    alloc.allocationSize=req.size;
    alloc.memoryTypeIndex=ctx.memoryType(req.memoryTypeBits,host ?
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK(vkAllocateMemory(device,&alloc,nullptr,&memory));
    VK_CHECK(vkBindBufferMemory(device,handle,memory,0));
    if(host) VK_CHECK(vkMapMemory(device,memory,0,size,0,&mapped));
}
void Buffer::upload(const Context& ctx,const void* data,VkDeviceSize n,VkBufferUsageFlags usage) {
    std::span<const std::byte> span{static_cast<const std::byte*>(data),size_t(n)};
    upload(ctx,{&span,1},usage);
}

void Buffer::upload(const Context& ctx,std::span<const std::span<const std::byte>> chunks,VkBufferUsageFlags usage) {
    VkDeviceSize n=0;
    for(auto chunk:chunks) n+=chunk.size();
    create(ctx,n,usage|VK_BUFFER_USAGE_TRANSFER_DST_BIT,false);
    if(!n) return;
    // Concatenate directly in a bounded staging window. A large static
    // scene no longer needs two more full copies of all vertices in RAM.
    Buffer staging;
    staging.create(ctx,std::min<VkDeviceSize>(n,32u*1024*1024),VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    size_t filled=0;
    VkDeviceSize offset=0;
    auto flush=[&] {
        ctx.immediate([&](auto cmd) {
            VkBufferCopy copy{0,offset,filled};
            vkCmdCopyBuffer(cmd,staging.handle,handle,1,&copy);
            VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            barrier.srcStageMask=VK_PIPELINE_STAGE_2_COPY_BIT; barrier.srcAccessMask=VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; barrier.dstAccessMask=VK_ACCESS_2_MEMORY_READ_BIT;
            VkDependencyInfo deps{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            deps.memoryBarrierCount=1; deps.pMemoryBarriers=&barrier;
            vkCmdPipelineBarrier2(cmd,&deps);
        });
        offset+=filled;
        filled=0;
    };
    for(auto chunk:chunks) {
        while(!chunk.empty()) {
            size_t count=std::min(chunk.size(),size_t(staging.size)-filled);
            std::memcpy(static_cast<std::byte*>(staging.mapped)+filled,chunk.data(),count);
            filled+=count;
            chunk=chunk.subspan(count);
            if(filled==staging.size) flush();
        }
    }
    if(filled) flush();
}
namespace {
struct Access {
    VkPipelineStageFlags2 stages;
    VkAccessFlags2 mask;
};
Access access(VkImageLayout layout) {
    switch(layout) {
    case VK_IMAGE_LAYOUT_GENERAL: return {VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                            VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT};
    case colorWrite: return {VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT};
    case depthWrite: return {VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT};
    case copySrc: return {VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT};
    case copyDst: return {VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT};
    case sampled: return {VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
    case VK_IMAGE_LAYOUT_UNDEFINED:
    case present: return {VK_PIPELINE_STAGE_2_NONE,0};
    default: throw std::logic_error("Unknown image access");
    }
}
}
void transition(VkCommandBuffer cmd,VkImage image,VkImageLayout from,VkImageLayout to,
                VkImageAspectFlags aspect,uint32_t mip,uint32_t count,uint32_t layers) {
    auto src=access(from), dst=access(to);
    // Chain the first WSI layout transition to the transfer-stage acquire wait.
    // The old pixels may be discarded, but the presentation engine must be done reading.
    if(from==VK_IMAGE_LAYOUT_UNDEFINED && to==copyDst) src.stages=VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask=src.stages; b.srcAccessMask=src.mask;
    b.dstStageMask=dst.stages; b.dstAccessMask=dst.mask;
    b.oldLayout=from; b.newLayout=to;
    b.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED; b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    b.image=image; b.subresourceRange={aspect,mip,count,0,layers};
    VkDependencyInfo deps{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    deps.imageMemoryBarrierCount=1; deps.pImageMemoryBarriers=&b;
    vkCmdPipelineBarrier2(cmd,&deps);
}
void blit(VkCommandBuffer cmd,VkImage src,VkImage dst,Size from,Size to,uint32_t srcMip,uint32_t dstMip,uint32_t layers) {
    VkImageBlit b{};
    b.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,srcMip,0,layers};
    b.srcOffsets[1]={int32_t(from.width),int32_t(from.height),1};
    b.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,dstMip,0,layers};
    b.dstOffsets[1]={int32_t(to.width),int32_t(to.height),1};
    vkCmdBlitImage(cmd,src,copySrc,dst,copyDst,1,&b,VK_FILTER_LINEAR);
}
void Texture::set(VkCommandBuffer cmd,VkImageLayout next) {
    if(layout==next && (next==sampled || next==copySrc)) return;
    transition(cmd,image,layout,next,aspect,0,levels,layers);
    layout=next;
}
void Texture::mipmaps(VkCommandBuffer cmd) {
    // Only the base level contains data on entry. Keep the entire chain in one
    // well-defined layout before returning it to its next consumer.
    Size extent=size;
    for(uint32_t mip=1;mip<levels;mip++) {
        transition(cmd,image,mip==1 ? layout : copyDst,copySrc,aspect,mip-1,1,layers);
        if(layout!=copyDst) transition(cmd,image,layout,copyDst,aspect,mip,1,layers);
        Size half{std::max(1u,extent.width/2),std::max(1u,extent.height/2)};
        blit(cmd,image,image,extent,half,mip-1,mip,layers);
        transition(cmd,image,copySrc,sampled,aspect,mip-1,1,layers);
        extent=half;
    }
    transition(cmd,image,levels>1 ? copyDst : layout,sampled,aspect,levels-1,1,layers);
    layout=sampled;
}
void Texture::reset() {
    base.reset(); view.reset(); image.reset(); memory.reset();
    layout=VK_IMAGE_LAYOUT_UNDEFINED;
}
void Texture::create(const Context& ctx,Size extent,VkFormat format,VkImageUsageFlags usage,uint32_t mips,uint32_t arrayLayers) {
    reset();
    aspect=format==depthFormat ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    size=extent; levels=mips; layers=arrayLayers;
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType=VK_IMAGE_TYPE_2D; info.format=format; info.extent={size.width,size.height,1};
    info.mipLevels=levels; info.arrayLayers=layers; info.samples=VK_SAMPLE_COUNT_1_BIT;
    info.tiling=VK_IMAGE_TILING_OPTIMAL; info.usage=usage;
    VK_CHECK(vkCreateImage(ctx.device,&info,nullptr,image.put(ctx.device)));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(ctx.device,image,&req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize=req.size;
    alloc.memoryTypeIndex=ctx.memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK(vkAllocateMemory(ctx.device,&alloc,nullptr,memory.put(ctx.device)));
    VK_CHECK(vkBindImageMemory(ctx.device,image,memory,0));
    VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    v.image=image; v.viewType=layers>1?VK_IMAGE_VIEW_TYPE_2D_ARRAY:VK_IMAGE_VIEW_TYPE_2D; v.format=format;
    v.subresourceRange={aspect,0,levels,0,layers};
    VK_CHECK(vkCreateImageView(ctx.device,&v,nullptr,view.put(ctx.device)));
    if(levels>1) {
        v.subresourceRange.levelCount=1;
        VK_CHECK(vkCreateImageView(ctx.device,&v,nullptr,base.put(ctx.device)));
    }
}
void Texture::target(const Context& ctx,Size extent,VkFormat format,bool mips) {
    VkImageUsageFlags usage=VK_IMAGE_USAGE_SAMPLED_BIT;
    usage|=format==depthFormat ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if(format==ldrFormat || mips) usage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if(mips) usage|=VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    create(ctx,extent,format,usage,mips ? std::bit_width(std::max(extent.width,extent.height)) : 1u);
}
void Texture::upload(const Context& ctx,const Image& pixelData) {
    pixelData.validate();
    Buffer staging;
    staging.create(ctx,pixelData.rgba.size(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(staging.mapped,pixelData.rgba.data(),pixelData.rgba.size());
    create(ctx,{pixelData.width,pixelData.height},ldrFormat,
           VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,
           std::bit_width(std::max(pixelData.width,pixelData.height)));
    ctx.immediate([&](auto cmd) {
        set(cmd,copyDst);
        VkBufferImageCopy copy{};
        copy.imageSubresource={aspect,0,0,1}; copy.imageExtent={size.width,size.height,1};
        vkCmdCopyBufferToImage(cmd,staging.handle,image,copyDst,1,&copy);
        mipmaps(cmd);
    });
}
void Texture::upload(const Context& ctx,const EnvironmentMap& panorama) {
    if(panorama.width()>ctx.properties.limits.maxImageDimension2D)
        throw std::length_error("Panorama exceeds device dimensions");
    auto pixels=panorama.rgba16f();
    Buffer staging;
    staging.create(ctx,pixels.size_bytes(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(staging.mapped,pixels.data(),pixels.size_bytes());
    create(ctx,{panorama.width(),panorama.height()},hdrFormat,
           VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,panorama.levels());
    std::vector<VkBufferImageCopy> copies(levels);
    VkDeviceSize offset=0;
    for(unsigned i=0;i<levels;i++) {
        auto& copy=copies[i];
        copy.bufferOffset=offset;
        copy.imageSubresource={aspect,i,0,1};
        copy.imageExtent={size.width>>i,size.height>>i,1};
        offset+=VkDeviceSize(copy.imageExtent.width)*copy.imageExtent.height*8;
    }
    if(offset!=pixels.size_bytes()) throw std::logic_error("Invalid environment mip chain");
    ctx.immediate([&](auto cmd) {
        set(cmd,copyDst);
        vkCmdCopyBufferToImage(cmd,staging.handle,image,copyDst,levels,copies.data());
        set(cmd,sampled);
    });
}
Sampler sampler(const Context& ctx,VkSamplerAddressMode mode,bool nearest,bool comparison,bool anisotropic,bool wrapLongitude) {
    VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.magFilter=info.minFilter=nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    info.mipmapMode=nearest ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR;
    info.addressModeU=info.addressModeV=info.addressModeW=mode;
    if(wrapLongitude) info.addressModeU=VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.compareEnable=comparison; info.compareOp=VK_COMPARE_OP_LESS_OR_EQUAL;
    info.anisotropyEnable=anisotropic && ctx.anisotropy;
    info.maxAnisotropy=std::min(8.f,ctx.properties.limits.maxSamplerAnisotropy);
    info.maxLod=VK_LOD_CLAMP_NONE;
    Sampler result;
    VK_CHECK(vkCreateSampler(ctx.device,&info,nullptr,result.put(ctx.device)));
    return result;
}

Pipeline computePipeline(const Context& ctx,VkPipelineLayout layout,std::span<const uint32_t> shader) {
    Pipeline pipeline;
        Owned<VkShaderModule,vkDestroyShaderModule> module;
        VkShaderModuleCreateInfo code{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        code.codeSize=shader.size_bytes(); code.pCode=shader.data();
        VK_CHECK(vkCreateShaderModule(ctx.device,&code,nullptr,module.put(ctx.device)));
        VkComputePipelineCreateInfo compute{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        compute.layout=layout;
        compute.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        compute.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
        compute.stage.pName="main";
        compute.stage.module=module;
        VK_CHECK(vkCreateComputePipelines(ctx.device,VK_NULL_HANDLE,1,&compute,nullptr,pipeline.put(ctx.device)));
    return pipeline;
}
Pipeline pipeline(const Context& ctx,VkPipelineLayout layout,std::span<const uint32_t> vertex,
                  std::span<const uint32_t> fragment,VkFormat color,bool depth,bool geometry,bool shadow,bool transparent,Coverage coverage) {
    auto module=[&](std::span<const uint32_t> code) {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize=code.size_bytes(); info.pCode=code.data();
        Owned<VkShaderModule,vkDestroyShaderModule> result;
        VK_CHECK(vkCreateShaderModule(ctx.device,&info,nullptr,result.put(ctx.device)));
        return result;
    };
    auto vs=module(vertex);
    Owned<VkShaderModule,vkDestroyShaderModule> fs;
    if(!fragment.empty()) fs=module(fragment);
    VkPipelineShaderStageCreateInfo stages[2]{};
    for(auto& stage:stages) {
        stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage.pName="main";
    }
    stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT; stages[0].module=vs;
    stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module=fs;
    VkVertexInputBindingDescription bindings[]={
        {0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX},
        {1,sizeof(uint32_t),VK_VERTEX_INPUT_RATE_INSTANCE}
    };
    VkVertexInputAttributeDescription attributes[]={
        {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,position)},
        {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,normal)},
        {2,0,VK_FORMAT_R32G32_SFLOAT,offsetof(Vertex,uv)},
        {3,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(Vertex,color)},
        {4,0,VK_FORMAT_R32G32_SFLOAT,offsetof(Vertex,detail)},
        {5,1,VK_FORMAT_R32_UINT,0}
    };
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    if(geometry) {
        // Depth-tested geometry uses an instanced ID stream. The 2D
        // canvas has the same vertex stride, without an instance binding.
        input.vertexBindingDescriptionCount=depth?2:1;
        input.pVertexBindingDescriptions=bindings;
        input.vertexAttributeDescriptionCount=depth?6:5;
        input.pVertexAttributeDescriptions=attributes;
    }
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount=viewport.scissorCount=1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode=VK_POLYGON_MODE_FILL; raster.cullMode=VK_CULL_MODE_NONE;
    raster.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE; raster.lineWidth=1;
    raster.depthBiasEnable=shadow; raster.depthBiasConstantFactor=1.35f; raster.depthBiasSlopeFactor=1.65f;
    VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    msaa.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable=depth; ds.depthWriteEnable=geometry && !transparent && coverage!=Coverage::ShadeEqual;
    ds.depthCompareOp=!geometry ? VK_COMPARE_OP_GREATER_OR_EQUAL :
        shadow ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_GREATER;
    VkPipelineColorBlendAttachmentState attachment{};
    attachment.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
    if(coverage==Coverage::WriteDepth) attachment.colorWriteMask=0;
    if(coverage==Coverage::ShadeEqual) ds.depthCompareOp=VK_COMPARE_OP_EQUAL;
    if(transparent) {
        attachment.blendEnable=VK_TRUE;
        attachment.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
        attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.colorBlendOp=VK_BLEND_OP_ADD;
        attachment.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
        attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.alphaBlendOp=VK_BLEND_OP_ADD;
    }
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount=color==VK_FORMAT_UNDEFINED?0:1;
    blend.pAttachments=&attachment;
    VkDynamicState dynamicStates[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount=2; dyn.pDynamicStates=dynamicStates;
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount=blend.attachmentCount;
    rendering.pColorAttachmentFormats=&color;
    rendering.depthAttachmentFormat=depth?depthFormat:VK_FORMAT_UNDEFINED;
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext=&rendering; info.stageCount=fragment.empty()?1:2; info.pStages=stages;
    info.pVertexInputState=&input; info.pInputAssemblyState=&assembly; info.pViewportState=&viewport;
    info.pRasterizationState=&raster; info.pMultisampleState=&msaa; info.pDepthStencilState=&ds;
    info.pColorBlendState=&blend; info.pDynamicState=&dyn; info.layout=layout;
    Pipeline result;
    VK_CHECK(vkCreateGraphicsPipelines(ctx.device,VK_NULL_HANDLE,1,&info,nullptr,result.put(ctx.device)));
    return result;
}
void beginPass(VkCommandBuffer cmd,Texture* color,Texture* depth,bool shadow,bool preserve) {
    Size size=color?color->size:depth->size;
    VkRenderingAttachmentInfo c{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    VkRenderingAttachmentInfo d{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea.extent={size.width,size.height}; info.layerCount=1;
    if(color) {
        color->set(cmd,colorWrite);
        c.imageView=color->attachment(); c.imageLayout=colorWrite;
        c.loadOp=preserve?VK_ATTACHMENT_LOAD_OP_LOAD:VK_ATTACHMENT_LOAD_OP_DONT_CARE; c.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        info.colorAttachmentCount=1; info.pColorAttachments=&c;
    }
    if(depth) {
        depth->set(cmd,depthWrite);
        d.imageView=depth->attachment(); d.imageLayout=depthWrite;
        d.loadOp=preserve?VK_ATTACHMENT_LOAD_OP_LOAD:VK_ATTACHMENT_LOAD_OP_CLEAR; d.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        d.clearValue.depthStencil={shadow?1.f:0.f,0};
        info.pDepthAttachment=&d;
    }
    vkCmdBeginRendering(cmd,&info);
    VkViewport view{0,0,float(size.width),float(size.height),0,1};
    vkCmdSetViewport(cmd,0,1,&view);
    vkCmdSetScissor(cmd,0,1,&info.renderArea);
}
void endPass(VkCommandBuffer cmd) {vkCmdEndRendering(cmd);}
} // namespace runeal::vk
