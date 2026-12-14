#include "ray_scene.hpp"
#include "waves.hpp"
#include "trace_comp.hpp"
#include "trace/shared.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace runeal {
namespace {
using namespace vk;
using namespace tracing;
constexpr uint32_t tileSize=128;
struct Tile {
    uint32_t x,y,width,height;
    uint32_t start,count,pad0=0,pad1=0;
};
struct TracePass {
    const Context& ctx;
    const RayScene& data;
    DescriptorLayout globals;
    DescriptorPool pool;
    PipelineLayout layout;
    Pipeline pipeline;
    VkDescriptorSet set{};
    Sampler repeat,longitude;
    Texture sky;
    std::vector<Texture> textures;
    Buffer frame,storage,readback;
    TracePass(const Context& ctx,const RayScene& scene,const Scene& world,const TraceFrame& info,const WaterPass& sea)
      :ctx(ctx),data(scene) {
        uint32_t maps=1+uint32_t(world.textures().size());
        auto& limits=ctx.properties.limits;
        if(maps+3>std::min(limits.maxPerStageDescriptorSamplers,limits.maxPerStageDescriptorSampledImages))
            throw std::length_error("Too many path tracer textures");
        constexpr auto as=VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        constexpr auto uniform=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        constexpr auto buffer=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        constexpr auto image=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        constexpr auto stage=VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutBinding bindings[]={{0,as,1,stage},{1,uniform,1,stage},{2,buffer,1,stage},
            {3,buffer,1,stage},{4,buffer,1,stage},{5,image,1,stage},{6,image,1,stage},
            {7,image,1,stage},{8,image,maps,stage}};
        VkDescriptorSetLayoutCreateInfo d{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        d.bindingCount=uint32_t(std::size(bindings)); d.pBindings=bindings;
        VK_CHECK(vkCreateDescriptorSetLayout(ctx.device,&d,nullptr,globals.put(ctx.device)));
        VkDescriptorSetLayout global=globals;
        VkPushConstantRange range{stage,0,sizeof(Tile)};
        VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        l.setLayoutCount=1; l.pSetLayouts=&global;
        l.pushConstantRangeCount=1; l.pPushConstantRanges=&range;
        VK_CHECK(vkCreatePipelineLayout(ctx.device,&l,nullptr,layout.put(ctx.device)));
        pipeline=computePipeline(ctx,layout,spv::trace_comp);
        VkDescriptorPoolSize counts[]={{as,1},{uniform,1},{buffer,3},{image,maps+3}};
        VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pc.maxSets=1; pc.poolSizeCount=uint32_t(std::size(counts)); pc.pPoolSizes=counts;
        VK_CHECK(vkCreateDescriptorPool(ctx.device,&pc,nullptr,pool.put(ctx.device)));
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool=pool;
        alloc.descriptorSetCount=1;
        alloc.pSetLayouts=&global;
        VK_CHECK(vkAllocateDescriptorSets(ctx.device,&alloc,&set));
        frame.create(ctx,sizeof(info),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        std::memcpy(frame.mapped,&info,sizeof(info));
        storage.create(ctx,sizeof(Pixel)*tileSize*tileSize,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,false);
        readback.create(ctx,storage.size,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        repeat=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_REPEAT);
        longitude=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,false,false,false,true);
        textures.resize(maps);
        textures[0].upload(ctx,{1,1,{255,255,255,255}});
        for(size_t i=1;i<maps;i++) textures[i].upload(ctx,world.textures()[i-1]);
        if(world.sky.panorama) sky.upload(ctx,*world.sky.panorama);
        std::vector<VkDescriptorImageInfo> tex;
        for(auto& t:textures) tex.push_back({repeat,t.view,sampled});
        VkDescriptorImageInfo environment[]={
            {longitude,world.sky.panorama?sky.view:textures[0].view,sampled},
            {repeat,sea.slopes.view,sampled},{repeat,sea.irradiance.view,sampled}};
        VkDescriptorBufferInfo buffers[]={{frame.handle,0,frame.size},{data.objects.handle,0,data.objects.size},
            {data.materials.handle,0,data.materials.size},{storage.handle,0,storage.size}};
        VkWriteDescriptorSetAccelerationStructureKHR acceleration{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
        acceleration.accelerationStructureCount=1;
        acceleration.pAccelerationStructures=&data.top.handle;
        VkWriteDescriptorSet writes[std::size(bindings)]{};
        for(size_t i=0;i<std::size(writes);i++) {
            auto& w=writes[i];
            w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet=set; w.dstBinding=uint32_t(i);
            w.descriptorCount=bindings[i].descriptorCount; w.descriptorType=bindings[i].descriptorType;
            if(i==0) w.pNext=&acceleration;
            else if(i<=4) w.pBufferInfo=buffers+i-1;
            else w.pImageInfo=i<8?environment+(i-5):tex.data();
        }
        vkUpdateDescriptorSets(ctx.device,uint32_t(std::size(writes)),writes,0,nullptr);
    }

    void trace(Film& film,Tile tile,uint32_t samples) {
        // Small dispatches bound the per-dispatch work even for 8K images.
        constexpr uint32_t group=8;
        ctx.immediate([&](VkCommandBuffer cmd) {
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
            for(tile.start=0;tile.start<samples;tile.start+=tile.count) {
                tile.count=std::min(4u,samples-tile.start);
                Tile request=tile;
                request.x+=film.origin.x;
                request.y+=film.origin.y;
                vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(request),&request);
                vkCmdDispatch(cmd,(tile.width+group-1)/group,(tile.height+group-1)/group,1);
                VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
                barrier.srcStageMask=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                barrier.srcAccessMask=VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
                barrier.dstStageMask=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_2_COPY_BIT;
                barrier.dstAccessMask=VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT|VK_ACCESS_2_TRANSFER_READ_BIT;
                VkDependencyInfo deps{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
                deps.memoryBarrierCount=1; deps.pMemoryBarriers=&barrier;
                vkCmdPipelineBarrier2(cmd,&deps);
            }
            VkBufferCopy region{0,0,tile.width*tile.height*sizeof(Pixel)};
            vkCmdCopyBuffer(cmd,storage.handle,readback.handle,1,&region);
        });
        const auto* src=static_cast<Pixel*>(readback.mapped);
        float inv=1.f/samples;
        for(uint32_t j=0;j<tile.height;++j) for(uint32_t i=0;i<tile.width;++i) {
            size_t index=size_t(tile.y+j)*film.size.width+tile.x+i;
            auto pixel=src[j*tile.width+i];
            film.radiance[index]=vec3(pixel.color)*inv;
            film.normal[index]=vec3(pixel.normal)*inv;
            film.albedo[index]=vec3(pixel.albedo)*inv;
            film.depth[index]=pixel.normal.w*inv;
        }
    }
};
} // namespace

struct PathTracer::Impl {
    Context ctx;
    RayFunctions api;
    explicit Impl(bool validation):ctx(RendererConfig{{},Quality::Ultra,validation},nullptr,Workload::Trace),api(ctx){}
};
PathTracer::PathTracer(bool validation):impl(std::make_unique<Impl>(validation)) {}
PathTracer::~PathTracer()=default;
std::string_view PathTracer::deviceName() const {return impl->ctx.properties.deviceName;}
uint32_t PathTracer::validationErrors() const {return impl->ctx.errors.load();}
Film PathTracer::render(const Scene& scene,TraceSettings cfg,std::function<void(const TraceProgress&)> progress) {
    validate(cfg);
    WaterPass sea(impl->ctx,scene.water.enabled && scene.water.waves>0);
    impl->ctx.immediate([&](VkCommandBuffer cmd){sea.record(cmd,scene.water,scene.sky,scene.time);});
    RayScene data(impl->api,scene,sea);
    auto& stats=data.stats;
    Size size=cfg.window().size;
    uint32_t nx=(size.width+tileSize-1)/tileSize,ny=(size.height+tileSize-1)/tileSize;
    stats.tilesTotal=nx*ny;
    if(progress) progress(stats);
    auto frame=prepareFrame(scene,cfg,data.lights);
    TracePass pass(impl->ctx,data,scene,frame,sea);
    auto film=exposure(scene,cfg,frame);
    for(uint32_t y=0;y<size.height;y+=tileSize) for(uint32_t x=0;x<size.width;x+=tileSize) {
        Tile tile{x,y,std::min(tileSize,size.width-x),std::min(tileSize,size.height-y)};
        pass.trace(film,tile,cfg.samples);
        ++stats.tilesDone;
        if(progress) progress(stats);
    }
    return film;
}
} // namespace runeal
