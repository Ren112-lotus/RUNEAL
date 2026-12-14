#include "resources.hpp"
#include "visibility.hpp"
#include "view_regions.hpp"
#include "timestamps.hpp"
#include <deque>
#include <chrono>

#include "canvas_vert.hpp"
#include "canvas_frag.hpp"
#include "mesh_vert.hpp"
#include "clip_vert.hpp"
#include "mask_frag.hpp"
#include "mask_vert.hpp"
#include "mask_clip_vert.hpp"
#include "early_frag.hpp"
#include "smooth_frag.hpp"
#include "mesh_frag.hpp"
#include "shadow_vert.hpp"
#include "shadow_frag.hpp"
#include "fullscreen_vert.hpp"
#include "sky_frag.hpp"
#include "composite_frag.hpp"
#include "bloom_frag.hpp"
#include "temporal_frag.hpp"
#include "film_frag.hpp"

#include <runeal/canvas.hpp>
#include <runeal/geometry.hpp>
#include <runeal/lighting.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <unordered_map>

namespace runeal {
namespace {
using namespace vk;
constexpr unsigned framesInFlight=2;
constexpr unsigned maxLights=24;

struct GpuLight { vec4 positionRadius, colorPower; };
// Match frame.glsl. Use only vec4 / mat4 to make the std140 offsets unambiguous.
struct alignas(16) Uniforms {
    mat4 vp[2], inverseVP[2], shadow[2];
    vec4 eye[2];
    vec4 sun, sunlight, ambient, zenith, horizon, fog, atmosphere;
    vec4 water, shallow, deep;
    vec4 lens, screen, options, shadowInfo;
    GpuLight lights[maxLights];
    mat4 previousVP;
    vec4 temporal;
    vec4 panorama, diffuseSH[9];
    vec4 tileScale;
    detail::LightTiles lightsByTile[3];
};
static_assert(sizeof(Uniforms)<=16384 && offsetof(Uniforms,lightsByTile)%16==0);
struct GpuInstance { mat4 world; vec4 tint; };
struct GpuMaterial { vec4 albedo, emission, params, extra, flags; };
struct Projection {uint32_t edge; float pixelU,pixelV;};
struct Push { uint32_t view, material, jointBase; int32_t weightBias; Projection atlas; uint32_t meanWind; };
static_assert(sizeof(Push)==32);
static_assert(sizeof(GpuInstance)==80 && sizeof(Influence)==32 && sizeof(GpuMaterial)==80 && sizeof(Vertex)==56);

struct Frame {
    VkCommandBuffer cmd{};
    Fence fence;
    Semaphore acquired;
    Buffer uniforms, instances, references, joints, readback, overlay, indirect;
    std::span<const CanvasBatch> canvasBatches;
    VkDescriptorSet globals{};
    Timestamps timestamps;
    FrameTimings timings;
    detail::Region lake;
    std::array<detail::ShadowScroll,2> scroll;
    uint32_t cached=0;
    bool pending=false;
};
struct Range { uint32_t first, count; int32_t vertex, weightBias; };
uint32_t shadowSize(Quality q) {
    constexpr uint32_t sizes[]={768,1536,2048,4096};
    return sizes[int(q)];
}
Size scaled(Size s,float scale) {
    return {std::max(1u,uint32_t(std::lround(s.width*scale))),
            std::max(1u,uint32_t(std::lround(s.height*scale)))};
}
mat4 shadowProjection(vec3 eye,vec3 dir,vec3 sun,float radius,float texels,bool persistent) {
    vec3 up=std::abs(sun.y)>0.97f ? vec3(0,0,1) : vec3(0,1,0);
    mat4 rotation=glm::lookAtRH(vec3(0),-sun,up);
    vec3 origin=vec3(rotation*vec4(eye+dir*radius*0.42f,1));
    // Snap the light-space origin so that stationary shadows do not swim.
    float step=2*radius/texels;
    // Keep the same world-space texel lattice while shifting the window
    // in small whole blocks. This avoids rebuilding the rigid layer on
    // every step. Sun direction changes still invalidate both projections.
    if(persistent) {
        step*=128.f;
        // Leave the depth transform fixed over normal walking distances.
        // Z changes require a complete refresh instead of an XY scroll.
        origin.z=std::round(origin.z/32.f)*32.f;
    }
    origin.x=std::round(origin.x/step)*step;
    origin.y=std::round(origin.y/step)*step;
    float reach=std::max(250.f,radius*2);
    mat4 view=glm::translate(mat4(1),-origin-vec3(0,0,reach))*rotation;
    return glm::orthoRH_ZO(-radius,radius,-radius,radius,0.1f,reach*2)*view;
}
Image makeNoise() {
    Image img{256,256,{}};
    img.rgba.resize(256*256*4);
    Random rng(85341);
    for(auto& b:img.rgba) b=uint8_t(rng.next()>>24);
    for(int y=0;y<256;++y) for(int x=0;x<256;++x)
        img.rgba[(y*256+x)*4+1]=img.rgba[(((y+17)&255)*256+((x+37)&255))*4];
    return img;
}

DescriptorLayout makeLayout(const Context& ctx,std::span<const VkDescriptorSetLayoutBinding> bindings) {
    VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    info.bindingCount=uint32_t(bindings.size()); info.pBindings=bindings.data();
    DescriptorLayout result;
    VK_CHECK(vkCreateDescriptorSetLayout(ctx.device,&info,nullptr,result.put(ctx.device)));
    return result;
}
std::vector<VkDescriptorSet> allocateSets(const Context& ctx,DescriptorPool& pool,
                VkDescriptorSetLayout layout,uint32_t count,uint32_t samplers) {
    VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,count*samplers},
                                 {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,count},
                                 {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,count*5}};
    VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    info.maxSets=count; info.poolSizeCount=3; info.pPoolSizes=sizes;
    VK_CHECK(vkCreateDescriptorPool(ctx.device,&info,nullptr,pool.put(ctx.device)));
    std::vector<VkDescriptorSetLayout> layouts(count,layout);
    std::vector<VkDescriptorSet> sets(count);
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool=pool; alloc.descriptorSetCount=count; alloc.pSetLayouts=layouts.data();
    VK_CHECK(vkAllocateDescriptorSets(ctx.device,&alloc,sets.data()));
    return sets;
}
void writeImages(VkDevice device,VkDescriptorSet set,uint32_t start,
                 std::span<const VkDescriptorImageInfo> images) {
    std::array<VkWriteDescriptorSet,12> writes{};
    for(size_t i=0;i<images.size();++i) {
        auto& w=writes[i];
        w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet=set; w.dstBinding=start+uint32_t(i); w.descriptorCount=1;
        w.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo=&images[i];
    }
    vkUpdateDescriptorSets(device,uint32_t(images.size()),writes.data(),0,nullptr);
}
void bindBuffer(VkDevice device,VkDescriptorSet set,uint32_t binding,const Buffer& buf,VkDescriptorType type) {
    VkDescriptorBufferInfo info{buf.handle,0,buf.size};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet=set; w.dstBinding=binding; w.descriptorCount=1; w.descriptorType=type;
    w.pBufferInfo=&info;
    vkUpdateDescriptorSets(device,1,&w,0,nullptr);
}
} // namespace

struct Renderer::Impl {
    RendererConfig config;
    Window* window;
    Context ctx;
    Swapchain swap;
    DescriptorLayout globalsLayout, texturesLayout;
    PipelineLayout layout;
    Pipeline meshes,transparent,shadows,sky,composite,temporal,bloom,film,canvas;
    Pipeline solid,mask,shade,depthOnly,smooth,smoothEqual;
    Sampler repeat, clamp, nearest, compare, surfaceSampler, panoramaSampler;
    std::shared_ptr<const EnvironmentMap> panorama;
    Texture radiance;
    bool panoramaBound=false;
    bool cacheDepth=false;
    struct StaticDepth {
        Texture map;
        mat4 projection{1};
        float wind=0;
        bool valid=false;
    } rigid[2];
    Texture noise, white, flatNormal, shadow[2], reflection, reflectionDepth,
            opaque, depth, resolved, history[2], glow, output;
    DescriptorPool globalPool, materialPool;
    Buffer vertices, indices, weights, materials, statics;
    std::vector<Texture> textures;
    std::vector<VkDescriptorSet> textureSets;
    std::vector<Range> ranges;
    std::vector<Projection> projection;
    std::vector<bool> cutout,noRelief;
    uint64_t geometryVersion{}, materialVersion{}, staticVersion{};
    std::array<Frame,framesInFlight> frames;
    uint32_t frameIndex{};
    uint32_t historyCount{};
    mat4 previousVP{1};
    Camera previousCamera;
    double previousTime{};
    Size size{0,0};
    bool dirty=true;
    bool srgbOutput=false;
    RenderStats stats;
    std::deque<FrameTimings> completed;
    void resolve(Frame& f) {
        if(!f.pending) return;
        f.timings.hasGpuTimes=f.timestamps.read(ctx.device,f.timings.gpuMs);
        if(completed.size()>=256) completed.pop_front();
        completed.push_back(f.timings);
        f.pending=false;
    }
    std::vector<Instance> instances;
    std::vector<PointLight> lights;
    detail::Visibility visibility;
    std::vector<GpuInstance> gpuInstances;
    std::vector<VkDrawIndexedIndirectCommand> commands;

    Impl(RendererConfig c,Window* w) : config(c),window(w),ctx(c,w),swap(ctx) {
        if(!(config.renderScale>=0.25f && config.renderScale<=3.f) || int(c.quality)<0 || int(c.quality)>3)
            throw std::invalid_argument("Invalid renderer configuration");
        setupPipelines();
        setupFrames();
        noise.upload(ctx,makeNoise());
        white.upload(ctx,{1,1,{255,255,255,255}});
        flatNormal.upload(ctx,{1,1,{128,128,255,255}});
        uint32_t n=std::min(ctx.properties.limits.maxImageDimension2D,shadowSize(c.quality));
        for(auto& s:shadow) s.create(ctx,{n,n},depthFormat,VK_IMAGE_USAGE_SAMPLED_BIT|
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    }
    ~Impl() {vkDeviceWaitIdle(ctx.device);}

    void setupPipelines();
    void setupFrames();
    void rebuild(Size target);
    void upload(const Scene& scene);
    Uniforms prepare(const Scene& scene,Frame& f);
    void record(Frame& f,bool capture,uint32_t image);
    bool render(const Scene& scene,Image* capture,const Canvas* overlay);
};

void Renderer::Impl::setupPipelines() {
    std::array<VkDescriptorSetLayoutBinding,17> globals{};
    for(uint32_t i=0;i<globals.size();++i) {
        VkDescriptorType type=i==0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER :
                            (i<3 || i==11 || i==12 || i==16) ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        VkShaderStageFlags stages=VK_SHADER_STAGE_FRAGMENT_BIT;
        if(i==0 || i==1 || i==16) stages|=VK_SHADER_STAGE_VERTEX_BIT;
        if(i==11 || i==12) stages=VK_SHADER_STAGE_VERTEX_BIT;
        globals[i]={i,type,1,stages,nullptr};
    }
    globalsLayout=makeLayout(ctx,globals);
    std::array<VkDescriptorSetLayoutBinding,5> maps{};
    for(uint32_t i=0;i<maps.size();++i)
        maps[i]={i,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
    texturesLayout=makeLayout(ctx,maps);
    VkDescriptorSetLayout layouts[]={globalsLayout,texturesLayout};
    VkPushConstantRange push{VK_SHADER_STAGE_ALL_GRAPHICS,0,sizeof(Push)};
    VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    info.setLayoutCount=2; info.pSetLayouts=layouts;
    info.pushConstantRangeCount=1; info.pPushConstantRanges=&push;
    VK_CHECK(vkCreatePipelineLayout(ctx.device,&info,nullptr,layout.put(ctx.device)));
    std::span<const uint32_t> vertex=spv::mesh_vert;
    if(ctx.clipDistance) vertex=spv::clip_vert;
    // Explicit early tests are safe for opaque geometry. A device without
    // clip distances uses fragment clipping in the reflected view.
    if(!ctx.clipDistance) meshes=pipeline(ctx,layout,vertex,spv::mesh_frag,hdrFormat,true,true);
    solid=pipeline(ctx,layout,vertex,spv::early_frag,hdrFormat,true,true);
    transparent=pipeline(ctx,layout,vertex,spv::mesh_frag,hdrFormat,true,true,false,true);
    std::span<const uint32_t> coverage=spv::mask_vert;
    if(ctx.clipDistance) coverage=spv::mask_clip_vert;
    mask=pipeline(ctx,layout,coverage,spv::mask_frag,hdrFormat,true,true,false,false,Coverage::WriteDepth);
    shade=pipeline(ctx,layout,vertex,spv::early_frag,hdrFormat,true,true,false,false,Coverage::ShadeEqual);
    smooth=pipeline(ctx,layout,vertex,spv::smooth_frag,hdrFormat,true,true);
    smoothEqual=pipeline(ctx,layout,vertex,spv::smooth_frag,hdrFormat,true,true,false,false,Coverage::ShadeEqual);
    shadows=pipeline(ctx,layout,spv::shadow_vert,spv::shadow_frag,VK_FORMAT_UNDEFINED,true,true,true);
    depthOnly=pipeline(ctx,layout,spv::shadow_vert,{},VK_FORMAT_UNDEFINED,true,true,true);
    sky=pipeline(ctx,layout,spv::fullscreen_vert,spv::sky_frag,hdrFormat,true,false);
    composite=pipeline(ctx,layout,spv::fullscreen_vert,spv::composite_frag,hdrFormat,false,false);
    if(config.temporalAA) temporal=pipeline(ctx,layout,spv::fullscreen_vert,spv::temporal_frag,hdrFormat,false,false);
    bloom=pipeline(ctx,layout,spv::fullscreen_vert,spv::bloom_frag,hdrFormat,false,false);
    repeat=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_REPEAT);
    clamp=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    nearest=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,true);
    compare=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,false,true);
    panoramaSampler=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,false,false,false,true);
    surfaceSampler=sampler(ctx,VK_SAMPLER_ADDRESS_MODE_REPEAT,false,false,true);
}
void Renderer::Impl::setupFrames() {
    auto sets=allocateSets(ctx,globalPool,globalsLayout,framesInFlight,11);
    for(unsigned i=0;i<frames.size();i++) {
        auto& f=frames[i];
        f.cmd=ctx.allocateCommand();
        if(config.profiling) f.timestamps.create(ctx);
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags=VK_FENCE_CREATE_SIGNALED_BIT;
        VK_CHECK(vkCreateFence(ctx.device,&fi,nullptr,f.fence.put(ctx.device)));
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VK_CHECK(vkCreateSemaphore(ctx.device,&si,nullptr,f.acquired.put(ctx.device)));
        f.globals=sets[i];
        f.uniforms.create(ctx,sizeof(Uniforms),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        bindBuffer(ctx.device,f.globals,0,f.uniforms,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    }
}

void Renderer::Impl::rebuild(Size target) {
    VK_CHECK(vkDeviceWaitIdle(ctx.device));
    if(window) swap.rebuild(target,config.vsync);
    size=window ? swap.size : target;
    Size internal=scaled(size,config.renderScale);
    uint32_t limit=ctx.properties.limits.maxImageDimension2D;
    if(!size.width || !size.height ||
        std::max({size.width,size.height,internal.width,internal.height})>limit)
        throw std::invalid_argument("Invalid output dimensions");
    bool srgb=window && (swap.format==VK_FORMAT_R8G8B8A8_SRGB || swap.format==VK_FORMAT_B8G8R8A8_SRGB);
    VkFormat finalFormat=srgb ? VK_FORMAT_R8G8B8A8_SRGB : ldrFormat;
    if(!film || srgbOutput!=srgb) {
        // Canvas vertices share the 3/3/2/4/2 binding layout with meshes.
        static_assert(sizeof(CanvasVertex)==sizeof(Vertex) &&
            offsetof(CanvasVertex,halfExtent)==offsetof(Vertex,normal) &&
            offsetof(CanvasVertex,uv)==offsetof(Vertex,uv) &&
            offsetof(CanvasVertex,color)==offsetof(Vertex,color) &&
            offsetof(CanvasVertex,local)==offsetof(Vertex,detail));
        canvas=pipeline(ctx,layout,spv::canvas_vert,spv::canvas_frag,finalFormat,false,true,false,true);
        srgbOutput=srgb;
        film=pipeline(ctx,layout,spv::fullscreen_vert,spv::film_frag,finalFormat,false,false);
    }
    auto mirror=scaled(internal,config.quality==Quality::Ultra?1.f:config.quality==Quality::Draft?0.375f:0.65f);
    reflection.target(ctx,mirror,hdrFormat);
    reflectionDepth.target(ctx,mirror,depthFormat);
    opaque.target(ctx,internal,hdrFormat);
    depth.target(ctx,internal,depthFormat);
    resolved.target(ctx,internal,hdrFormat);
    if(config.temporalAA) for(auto& h:history) h.target(ctx,internal,hdrFormat);
    historyCount=0;
    glow.target(ctx,scaled(internal,0.5f),hdrFormat,true);
    output.create(ctx,size,finalFormat,VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    VkDescriptorImageInfo images[]={
        {repeat,noise.view,sampled},{compare,shadow[0].view,sampled},{compare,shadow[1].view,sampled},
        {clamp,reflection.view,sampled},{clamp,opaque.view,sampled},{nearest,depth.view,sampled},
        {clamp,resolved.view,sampled},{clamp,glow.view,sampled}
    };
    for(unsigned i=0;i<framesInFlight;i++) {
        auto& f=frames[i];
        writeImages(ctx.device,f.globals,3,images);
        VkDescriptorImageInfo post[]={
            {clamp,config.temporalAA?history[1-i].view:resolved.view,sampled},
            {clamp,config.temporalAA?history[i].view:resolved.view,sampled}};
        writeImages(ctx.device,f.globals,13,post);
    }
    dirty=false;
}
void Renderer::Impl::upload(const Scene& scene) {
    bool changeSky=!panoramaBound || scene.sky.panorama!=panorama;
    bool changeAssets=scene.geometryVersion()!=geometryVersion || scene.materialVersion()!=materialVersion;
    bool changeStatic=scene.staticVersion()!=staticVersion;
    if(!changeAssets && !changeSky && !changeStatic) return;
    VK_CHECK(vkDeviceWaitIdle(ctx.device));
    historyCount=0;
    if(changeSky) {
        panoramaBound=false;
        panorama=scene.sky.panorama;
        if(panorama) radiance.upload(ctx,*panorama);
        else radiance.reset();
        VkDescriptorImageInfo image[]={{panoramaSampler,panorama?radiance.view:white.view,sampled}};
        for(auto& f:frames) writeImages(ctx.device,f.globals,15,image);
        panoramaBound=true;
    }
    if(changeAssets || changeStatic) for(auto& r:rigid) r.valid=false;
    if(changeStatic) {
        auto objects=scene.statics();
        cacheDepth=objects.size()>=128 && config.quality>=Quality::High;
        for(auto& r:rigid) {
            if(cacheDepth && !r.map.image)
                r.map.create(ctx,shadow[0].size,depthFormat,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
            if(!cacheDepth) r.map.reset();
        }
        if(objects.size()>ctx.properties.limits.maxStorageBufferRange/sizeof(GpuInstance))
            throw std::length_error("Static instance table exceeds device limit");
        std::vector<GpuInstance> data;
        data.reserve(objects.size());
        for(auto& item:objects) data.push_back({item.world,item.model.tint});
        statics.upload(ctx,data.data(),data.size()*sizeof(GpuInstance),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        for(auto& f:frames) bindBuffer(ctx.device,f.globals,1,statics,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
        staticVersion=scene.staticVersion();
    }
    if(!changeAssets) return;
    if(scene.geometryVersion()!=geometryVersion) {
        std::vector<std::span<const std::byte>> vertexData,indexData,influenceData;
        uint64_t nv=0,ni=0,nw=0;
        ranges.clear();
        for(auto& mesh:scene.meshes()) {
            ranges.push_back({uint32_t(ni),uint32_t(mesh.indices.size()),int32_t(nv),int32_t(nw)-int32_t(nv)});
            vertexData.push_back(std::as_bytes(std::span(mesh.vertices)));
            indexData.push_back(std::as_bytes(std::span(mesh.indices)));
            if(!mesh.influences.empty()) influenceData.push_back(std::as_bytes(std::span(mesh.influences)));
            nv+=mesh.vertices.size(); ni+=mesh.indices.size(); nw+=mesh.influences.size();
            if(nv>INT32_MAX || ni>UINT32_MAX) throw std::length_error("Scene is too large for indexed drawing");
        }
        if(nw*sizeof(Influence)>ctx.properties.limits.maxStorageBufferRange)
            throw std::length_error("Skin weights exceed device limit");
        vertices.upload(ctx,vertexData,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        indices.upload(ctx,indexData,VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        weights.upload(ctx,influenceData,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        for(auto& f:frames) bindBuffer(ctx.device,f.globals,11,weights,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
        textures.clear();
        textures.resize(scene.textures().size());
        for(size_t i=0;i<textures.size();++i) textures[i].upload(ctx,scene.textures()[i]);
        geometryVersion=scene.geometryVersion();
    }
    std::vector<GpuMaterial> values;
    textureSets=allocateSets(ctx,materialPool,texturesLayout,uint32_t(scene.materials().size())+1,5);
    std::array<VkDescriptorImageInfo,5> plain;
    plain.fill({surfaceSampler,white.view,sampled});
    writeImages(ctx.device,textureSets.back(),0,plain);
    auto view=[&](TextureId id,bool normal=false)->VkImageView {
        return id?textures.at(id.index).view:normal?flatNormal.view:white.view;
    };
    projection.clear();
    cutout.clear();
    noRelief.clear();
    for(auto& m:scene.materials()) {
        Projection grid{};
        if(m.projectionAtlas) {
            const auto& image=scene.get(m.albedo);
            grid={m.projectionAtlas,1.f/image.width,1.f/image.height};
        }
        projection.push_back(grid);
        cutout.push_back(m.alphaCutoff>0);
        noRelief.push_back(m.surface==Surface::Foliage || m.surface==Surface::Blossom ||
                           m.surface==Surface::Standard || m.surface==Surface::Unlit);
        // Stack selection bounds grazing angles. Filter the premultiplied
        // projection maps with the same trilinear footprint for both channels.
        VkSampler paint=m.projectionAtlas?VkSampler(clamp):VkSampler(surfaceSampler);
        VkDescriptorImageInfo images[]={{paint,view(m.albedo),sampled},
            {paint,view(m.normal,true),sampled},{surfaceSampler,view(m.metalRough),sampled},
            {surfaceSampler,view(m.emissive),sampled},
            {surfaceSampler,view(m.occlusion),sampled}};
        writeImages(ctx.device,textureSets[values.size()],0,images);
        values.push_back({m.baseColor,vec4(m.emission,m.alphaCutoff),
            vec4(m.roughness,m.metallic,m.normalScale,float(m.surface)),
            vec4(m.textureScale,m.indirect,m.normal?1.f:0.f,float((m.albedo?1:0)|(m.metalRough?2:0)|(m.emissive?4:0)|(m.occlusion?8:0))),
            vec4(m.occlusionStrength,m.blend || m.transmission>0?1.f:0.f,m.ior,m.transmission)});
    }
    if(values.size()*sizeof(GpuMaterial)>ctx.properties.limits.maxStorageBufferRange)
        throw std::length_error("Material table exceeds device limit");
    materials.upload(ctx,values.data(),values.size()*sizeof(GpuMaterial),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    for(auto& f:frames) bindBuffer(ctx.device,f.globals,2,materials,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    materialVersion=scene.materialVersion();
}

Uniforms Renderer::Impl::prepare(const Scene& scene,Frame& f) {
    scene.gatherDynamic(instances,lights);
    const Camera& cam=scene.camera;
    const auto& sky=scene.sky;
    const auto& water=scene.water;
    const auto& lens=scene.lens;
    if(!(glm::length(sky.sunDirection)>0.001f && sky.shadowDistance>0 && sky.fogHeight>0 && water.clarity>0))
        throw std::invalid_argument("Invalid environment parameters");
    vec3 sun=glm::normalize(sky.sunDirection);
    Uniforms u{};
    u.panorama={1,0,0,-1};
    if(panorama) {
        if(!(sky.panoramaIntensity>=0) || !std::isfinite(sky.panoramaRotation))
            throw std::invalid_argument("Invalid sky illumination");
        u.panorama={std::cos(sky.panoramaRotation),std::sin(sky.panoramaRotation),
                    sky.panoramaIntensity,float(panorama->levels()-1)};
        for(unsigned i=0;i<9;i++) u.diffuseSH[i]=vec4(panorama->coefficients()[i],0);
    }
    const mat4 stable=cam.projection(float(size.width)/size.height)*cam.view();
    u.vp[0]=stable;
    if(config.temporalAA) {
        if(glm::distance(cam.position,previousCamera.position)>4.f ||
            glm::dot(cam.direction(),previousCamera.direction())<0.90f ||
            std::abs(cam.verticalFov-previousCamera.verticalFov)>7.f ||
            std::abs(scene.time-previousTime)>0.3) historyCount=0;
        constexpr vec2 halton[]={{0.5f,1.f/3},{0.25f,2.f/3},{0.75f,1.f/9},{0.125f,4.f/9},
                                {0.625f,7.f/9},{0.375f,2.f/9},{0.875f,5.f/9},{0.0625f,8.f/9}};
        vec2 jitter=(halton[historyCount%8]-vec2(0.4453125f,0.5f))*2.f/vec2(opaque.size.width,opaque.size.height);
        mat4 shift(1);
        shift[3]=vec4(jitter,0,1);
        u.vp[0]=shift*u.vp[0];
        u.previousVP=previousVP;
        u.temporal={1.f-1.f/(1.f+float(historyCount)),float(historyCount%8),1.f,float(scene.time-previousTime)};
    }
    mat4 mirror=place({0,water.level*2,0},{1,-1,1});
    u.vp[1]=u.vp[0]*mirror;
    u.inverseVP[0]=glm::inverse(u.vp[0]);
    u.inverseVP[1]=mirror*u.inverseVP[0];
    u.eye[0]=vec4(cam.position,1);
    u.eye[1]=mirror*u.eye[0];
    float nearRadius=sky.shadowDistance*0.235f;
    float farRadius=sky.shadowDistance;
    u.shadow[0]=shadowProjection(cam.position,cam.direction(),sun,nearRadius,float(shadow[0].size.width),cacheDepth);
    u.shadow[1]=shadowProjection(cam.position,cam.direction(),sun,farRadius,float(shadow[1].size.width),cacheDepth);
    u.sun=vec4(sun,float(scene.time));
    u.sunlight=vec4(sky.sunlight,sky.sunRadius);
    u.ambient=vec4(sky.ambient,sky.night);
    u.zenith=vec4(sky.zenith,sky.clouds);
    u.horizon=vec4(sky.horizon,sky.wind);
    u.fog=vec4(sky.fog,sky.fogDensity);
    u.atmosphere=vec4(sky.fogHeight,sky.shafts,cam.nearPlane,cam.farPlane);
    u.water={water.level,water.waves,water.clarity,water.enabled?1.f:0.f};
    u.shallow=vec4(water.shallow,water.foam);
    u.deep=vec4(water.deep,0);
    u.lens={lens.exposure,lens.bloom,lens.saturation,lens.vignette};
    u.screen={opaque.size.width,opaque.size.height,size.width,size.height};
    u.options={float(config.quality),lens.contrast,srgbOutput?1.f:0.f,0};
    u.shadowInfo={nearRadius,farRadius,float(shadow[0].size.width),sky.aurora};
    if(lights.size()>maxLights) {
        std::partial_sort(lights.begin(),lights.begin()+maxLights,lights.end(),[&](auto& a,auto& b){
            return glm::length(a.position-cam.position)<glm::length(b.position-cam.position);
        });
    }
    stats.lights=uint32_t(std::min<size_t>(lights.size(),maxLights));
    u.options.w=float(stats.lights);
    for(unsigned i=0;i<stats.lights;++i) {
        auto& p=lights[i];
        u.lights[i]={vec4(p.position,p.light.radius),vec4(p.light.color,p.light.intensity)};
    }
    f.lake=detail::reflectionRegion(cam,float(size.width)/size.height,water,reflection.size);
    using Grid=detail::LightTiles;
    u.tileScale={float(Grid::columns)/opaque.size.width,float(Grid::rows)/opaque.size.height,
                 float(Grid::columns)/reflection.size.width,float(Grid::rows)/reflection.size.height};
    auto visibleLights=std::span(lights).first(stats.lights);
    u.lightsByTile[0].build(u.vp[0],visibleLights);
    if(!f.lake.empty()) {
        u.lightsByTile[1].build(u.vp[1],visibleLights);
        u.lightsByTile[2].build(u.vp[0],visibleLights,true);
    }
    float focal=0.5f/std::tan(glm::radians(cam.verticalFov*0.5f));
    vec2 guard(1);
    if(config.temporalAA) guard+=1.f/vec2(opaque.size.width,opaque.size.height);
    detail::Views views{{stable,f.lake.crop(reflection.size)*stable*mirror,u.shadow[0],u.shadow[1]},
                        {vec3(u.eye[0]),vec3(u.eye[1])},
                        {opaque.size.height*focal,reflection.size.height*focal,
                         0.5f*u.shadowInfo.z/nearRadius,0.5f*u.shadowInfo.z/farRadius},
                        guard,water.level,sky.wind,!f.lake.empty(),config.quality};
    f.cached=0;
    if(cacheDepth) for(unsigned i=0;i<2;++i)
        if(rigid[i].valid && rigid[i].wind==sky.wind) {
            if(rigid[i].projection==u.shadow[i]) f.cached|=1u<<i;
            else views.scroll[i]=detail::shadowScroll(rigid[i].projection,u.shadow[i],shadow[i].size);
        }
    views.cachedShadows=f.cached;
    views.sun=sun;
    f.scroll=views.scroll;
    views.reflectionFootprint=1.f/(1.f+0.65f*std::min(std::abs(water.waves),1.f));
    visibility.collect(scene,views,instances);
    stats.visible=visibility.visible;
    if(ctx.multiDraw) {
        // A masked object can appear in both the coverage and colour
        // passes. The shadow layers and exposed strips partition their batches.
        size_t entries=0;
        for(unsigned p=0;p<4;p++) entries+=visibility.draws.batches[p].size()*(p<2?2:1);
        size_t bytes=entries*sizeof(VkDrawIndexedIndirectCommand);
        if(f.indirect.size<bytes)
            f.indirect.create(ctx,std::bit_ceil(std::max<size_t>(bytes,4096)),VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
    }
    auto& ids=visibility.draws.indices;
    size_t referenceBytes=ids.size()*sizeof(uint32_t);
    if(!f.references.handle || f.references.size<referenceBytes)
        f.references.create(ctx,std::bit_ceil(std::max<size_t>(referenceBytes,4096)),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    if(referenceBytes) std::memcpy(f.references.mapped,ids.data(),referenceBytes);
    gpuInstances.clear();
    for(auto& item:instances) gpuInstances.push_back({item.world,item.model.tint});
    auto& poses=visibility.poses;
    size_t bytes=gpuInstances.size()*sizeof(GpuInstance);
    auto limit=ctx.properties.limits.maxStorageBufferRange;
    if(bytes>limit) throw std::length_error("Instance buffer exceeds device limit");
    if(!f.instances.handle || f.instances.size<bytes) {
        size_t capacity=std::min<size_t>(limit,std::bit_ceil(std::max<size_t>(bytes,65536)));
        f.instances.create(ctx,capacity,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        bindBuffer(ctx.device,f.globals,16,f.instances,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    }
    if(bytes) std::memcpy(f.instances.mapped,gpuInstances.data(),bytes);
    bytes=poses.size()*sizeof(mat4);
    if(bytes>limit) throw std::length_error("Joint palette exceeds device limit");
    if(!f.joints.handle || f.joints.size<bytes) {
        f.joints.create(ctx,std::max<size_t>(bytes,64),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        bindBuffer(ctx.device,f.globals,12,f.joints,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    }
    if(bytes) std::memcpy(f.joints.mapped,poses.data(),bytes);
    std::memcpy(f.uniforms.mapped,&u,sizeof(u));
    return u;
}

void Renderer::Impl::record(Frame& f,bool capture,uint32_t image) {
    auto cmd=f.cmd;
    VK_CHECK(vkResetCommandBuffer(cmd,0));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd,&begin));
    f.timestamps.begin(cmd);
    constexpr auto graphics=VK_PIPELINE_BIND_POINT_GRAPHICS;
    VkDeviceSize offset=0;
    vkCmdBindVertexBuffers(cmd,0,1,&vertices.handle,&offset);
    vkCmdBindVertexBuffers(cmd,1,1,&f.references.handle,&offset);
    vkCmdBindIndexBuffer(cmd,indices.handle,0,VK_INDEX_TYPE_UINT32);
    auto& batches=visibility.draws.batches;
    vkCmdBindDescriptorSets(cmd,graphics,layout,0,1,&f.globals,0,nullptr);
    auto constants=[&](uint32_t view,uint32_t material,uint32_t base=UINT32_MAX,int32_t bias=0,
                       Projection atlas={},bool meanWind=false) {
        Push push{view,material,base,bias,atlas,uint32_t(meanWind)};
        vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_ALL_GRAPHICS,0,sizeof(Push),&push);
    };
    auto fullscreen=[&](VkPipeline p,uint32_t view=0) {
        vkCmdBindPipeline(cmd,graphics,p);
        constants(view,0);
        vkCmdDraw(cmd,3,1,0,0);
        ++stats.drawCalls;
    };
    // Keep the order established by visibility (in particular for glass).
    // Batches can share an indirect command only when their pipeline,
    // descriptor sets and push constants match. A rigid mesh never uses
    // weightBias. Singletons and devices without firstInstance use direct draws.
    using Command=VkDrawIndexedIndirectCommand;
    commands.clear();
    auto limit=ctx.multiDraw?ctx.properties.limits.maxDrawIndirectCount:1u;
    enum class Layer { All, Rigid, Moving };
    auto draw=[&](uint32_t pass,VkPipeline pipeline,bool alpha,bool blend,Layer layer=Layer::All,
                  VkPipeline simple=VK_NULL_HANDLE,uint32_t strip=0) {
        VkPipeline bound=VK_NULL_HANDLE;
        uint32_t material=UINT32_MAX,joints=UINT32_MAX,count=0;
        int32_t bias=0;
        Command first{};
        auto submit=[&] {
            if(!count) return;
            if(count==1) {
                vkCmdDrawIndexed(cmd,first.indexCount,first.instanceCount,first.firstIndex,
                                 first.vertexOffset,first.firstInstance);
            } else {
                auto start=(commands.size()-count)*sizeof(Command);
                vkCmdDrawIndexedIndirect(cmd,f.indirect.handle,start,count,sizeof(Command));
            }
            ++stats.drawCalls;
            count=0;
        };
        for(auto& b:batches[pass]) {
            if(b.blend!=blend || (!blend && cutout[b.material]!=alpha)) continue;
            if(layer!=Layer::All && (layer==Layer::Rigid)!=b.staticShadow) continue;
            if(b.strip!=strip) continue;
            auto& r=ranges[b.mesh];
            int32_t weight=b.jointBase==UINT32_MAX?0:r.weightBias;
            if(count==limit || material!=b.material || joints!=b.jointBase || bias!=weight) submit();
            Command entry{r.count,b.count,r.first,r.vertex,b.first};
            if(!count) {
                // A material transition has already flushed the previous
                // indirect group. All of these variants use the same layout.
                auto selected=simple && noRelief[b.material]?simple:pipeline;
                if(bound!=selected) {
                    vkCmdBindPipeline(cmd,graphics,selected);
                    bound=selected;
                }
                if(material!=b.material && (pass<2 || alpha))
                    vkCmdBindDescriptorSets(cmd,graphics,layout,1,1,&textureSets[b.material],0,nullptr);
                material=b.material;
                joints=b.jointBase;
                bias=weight;
                constants(pass%2,material,joints,bias,projection[material],layer==Layer::Rigid);
                first=entry;
            } else {
                if(count==1) commands.push_back(first);
                commands.push_back(entry);
            }
            ++count;
            uint64_t n=uint64_t(r.count/3)*b.count;
            stats.triangles+=n;
            stats.passTriangles[pass]+=n;
        }
        submit();
    };
    auto surfaces=[&](unsigned pass) {
        draw(pass,mask,true,false);
        if(pass==1 && !ctx.clipDistance) draw(pass,meshes,false,false);
        else draw(pass,solid,false,false,Layer::All,smooth);
        draw(pass,shade,true,false,Layer::All,smoothEqual);
    };
    auto casters=[&](uint32_t pass,Layer layer,uint32_t strip=0) {
        draw(pass,depthOnly,false,false,layer,VK_NULL_HANDLE,strip);
        draw(pass,shadows,true,false,layer,VK_NULL_HANDLE,strip);
    };
    auto copyDepth=[&](Texture& src,Texture& dst,detail::Region from,detail::Region to) {
        src.set(cmd,copySrc);
        dst.set(cmd,copyDst);
        VkImageCopy region{};
        region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1};
        region.srcOffset={int32_t(from.x),int32_t(from.y),0};
        region.dstOffset={int32_t(to.x),int32_t(to.y),0};
        region.extent={from.width,from.height,1};
        vkCmdCopyImage(cmd,src.image,copySrc,dst.image,copyDst,1,&region);
    };
    for(unsigned cascade=0;cascade<2;++cascade) {
        auto& dst=shadow[cascade];
        if(cacheDepth) {
            auto& src=rigid[cascade].map;
            detail::Region full{0,0,dst.size.width,dst.size.height};
            auto& shift=f.scroll[cascade];
            if(shift.active()) {
                // Reuse the working target as scratch so scrolling a cascade
                // needs no additional full-size image. Preserve the overlap
                // and clear each exposed strip before rendering into it.
                copyDepth(src,dst,shift.source,shift.destination);
                beginPass(cmd,nullptr,&dst,true,true);
                VkClearAttachment clear{};
                clear.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;
                clear.clearValue.depthStencil={1.f,0};
                for(uint32_t i=0;i<2;i++) {
                    auto& area=shift.exposed[i];
                    if(area.empty()) continue;
                    VkRect2D rect{{int32_t(area.x),int32_t(area.y)},{area.width,area.height}};
                    VkClearRect region{rect,0,1};
                    vkCmdClearAttachments(cmd,1,&clear,1,&region);
                    vkCmdSetScissor(cmd,0,1,&rect);
                    casters(cascade+2,Layer::Rigid,i);
                }
                endPass(cmd);
                copyDepth(dst,src,full,full);
                src.set(cmd,copySrc);
            } else {
                if(!(f.cached&(1u<<cascade))) {
                    beginPass(cmd,nullptr,&src,true);
                    casters(cascade+2,Layer::Rigid);
                    endPass(cmd);
                }
                copyDepth(src,dst,full,full);
            }
        }
        beginPass(cmd,nullptr,&dst,true,cacheDepth);
        casters(cascade+2,cacheDepth?Layer::Moving:Layer::All);
        endPass(cmd);
        dst.set(cmd,sampled);
        f.timestamps.mark(cmd,cascade+1);
    }
    if(!f.lake.empty()) {
        beginPass(cmd,&reflection,&reflectionDepth);
        VkRect2D area{{int32_t(f.lake.x),int32_t(f.lake.y)},{f.lake.width,f.lake.height}};
        vkCmdSetScissor(cmd,0,1,&area);
        surfaces(1);
        fullscreen(sky,1);
        if(!batches[1].empty() && batches[1].back().blend) draw(1,transparent,false,true);
        endPass(cmd);
    }
    reflection.set(cmd,sampled);
    f.timestamps.mark(cmd,3);
    beginPass(cmd,&opaque,&depth);
    surfaces(0);
    fullscreen(sky);
    endPass(cmd);
    opaque.set(cmd,sampled);
    depth.set(cmd,sampled);
    f.timestamps.mark(cmd,4);

    beginPass(cmd,&resolved,nullptr);
    fullscreen(composite);
    endPass(cmd);
    if(!batches[0].empty() && batches[0].back().blend) {
        beginPass(cmd,&resolved,&depth,false,true);
        draw(0,transparent,false,true);
        endPass(cmd);
    }
    resolved.set(cmd,sampled);
    f.timestamps.mark(cmd,5);

    if(config.temporalAA) {
        depth.set(cmd,sampled);
        history[1-frameIndex].set(cmd,sampled);
        beginPass(cmd,&history[frameIndex],nullptr);
        fullscreen(temporal);
        endPass(cmd);
        history[frameIndex].set(cmd,sampled);
    }
    f.timestamps.mark(cmd,6);
    beginPass(cmd,&glow,nullptr);
    fullscreen(bloom);
    endPass(cmd);
    glow.mipmaps(cmd);
    f.timestamps.mark(cmd,7);

    beginPass(cmd,&output,nullptr);
    fullscreen(film);
    if(!f.canvasBatches.empty()) {
        vkCmdBindPipeline(cmd,graphics,canvas);
        vkCmdBindVertexBuffers(cmd,0,1,&f.overlay.handle,&offset);
        for(auto& run:f.canvasBatches) {
            const auto& set=run.material?textureSets[run.material.index]:textureSets.back();
            vkCmdBindDescriptorSets(cmd,graphics,layout,1,1,&set,0,nullptr);
            constants(0,run.material.index);
            vkCmdDraw(cmd,run.count,1,run.first,0);
            ++stats.drawCalls;
            stats.triangles+=run.count/3;
        }
    }
    endPass(cmd);
    output.set(cmd,copySrc);
    if(window) {
        auto dst=swap.images[image];
        transition(cmd,dst,VK_IMAGE_LAYOUT_UNDEFINED,copyDst);
        blit(cmd,output.image,dst,size,size);
        transition(cmd,dst,copyDst,present);
    }
    if(capture) {
        VkBufferImageCopy c{};
        c.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        c.imageExtent={size.width,size.height,1};
        vkCmdCopyImageToBuffer(cmd,output.image,copySrc,f.readback.handle,1,&c);
        VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        barrier.srcStageMask=VK_PIPELINE_STAGE_2_COPY_BIT; barrier.srcAccessMask=VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask=VK_PIPELINE_STAGE_2_HOST_BIT; barrier.dstAccessMask=VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo info{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        info.memoryBarrierCount=1; info.pMemoryBarriers=&barrier;
        vkCmdPipelineBarrier2(cmd,&info);
    }
    f.timestamps.mark(cmd,8);
    if(!commands.empty())
        std::memcpy(f.indirect.mapped,commands.data(),commands.size()*sizeof(Command));
    VK_CHECK(vkEndCommandBuffer(cmd));
}
bool Renderer::Impl::render(const Scene& scene,Image* capture,const Canvas* overlay) {
    Size target=window ? window->framebufferSize() : config.size;
    if(!target.width || !target.height) {
        if(window) return false;
        throw std::invalid_argument("Empty offscreen extent");
    }
    if(dirty || target!=size) rebuild(target);
    stats={size};
    auto& f=frames[frameIndex];
    VkFence fence=f.fence;
    VK_CHECK(vkWaitForFences(ctx.device,1,&fence,VK_TRUE,UINT64_MAX));
    resolve(f);
    upload(scene);
    using Timer=std::chrono::steady_clock;
    auto start=config.profiling?Timer::now():Timer::time_point{};
    auto uniforms=prepare(scene,f);
    if(config.profiling) f.timings.prepareMs=std::chrono::duration<double,std::milli>(Timer::now()-start).count();
    f.canvasBatches={};
    if(overlay && !overlay->batches().empty()) {
        for(auto& run:overlay->batches()) if(run.material) scene.get(run.material);
        auto stream=overlay->vertices();
        if(f.overlay.size<stream.size_bytes()) f.overlay.create(ctx,std::bit_ceil(stream.size_bytes()),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        std::memcpy(f.overlay.mapped,stream.data(),stream.size_bytes());
        f.canvasBatches=overlay->batches();
    }
    size_t bytes=size_t(size.width)*size.height*4;
    if(capture && f.readback.size<bytes) f.readback.create(ctx,bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT);

    uint32_t image=0;
    if(window) {
        auto result=vkAcquireNextImageKHR(ctx.device,swap.swapchain,UINT64_MAX,f.acquired,VK_NULL_HANDLE,&image);
        if(result==VK_ERROR_OUT_OF_DATE_KHR) { dirty=true; return false; }
        if(result==VK_SUBOPTIMAL_KHR) dirty=true;
        else check(result,"vkAcquireNextImageKHR");
    }
    if(config.profiling) start=Timer::now();
    record(f,capture!=nullptr,image);
    if(config.profiling) {
        f.timings.recordMs=std::chrono::duration<double,std::milli>(Timer::now()-start).count();
        f.timings.triangles=stats.triangles;
    }
    VkSemaphore acquired=f.acquired;
    VkPipelineStageFlags stage=VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount=1; submit.pCommandBuffers=&f.cmd;
    if(window) {
        submit.waitSemaphoreCount=submit.signalSemaphoreCount=1;
        submit.pWaitSemaphores=&acquired; submit.pWaitDstStageMask=&stage;
        submit.pSignalSemaphores=&swap.ready[image];
    }
    VK_CHECK(vkResetFences(ctx.device,1,&fence));
    VK_CHECK(vkQueueSubmit(ctx.queue,1,&submit,fence));
    f.pending=config.profiling;
    if(cacheDepth) for(unsigned i=0;i<2;++i) {
        rigid[i].projection=uniforms.shadow[i];
        rigid[i].wind=uniforms.horizon.w;
        rigid[i].valid=true;
    }
    if(window) {
        VkPresentInfoKHR info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        info.waitSemaphoreCount=1; info.pWaitSemaphores=&swap.ready[image];
        info.swapchainCount=1; info.pSwapchains=&swap.swapchain; info.pImageIndices=&image;
        VkResult result=vkQueuePresentKHR(ctx.queue,&info);
        if(result==VK_ERROR_OUT_OF_DATE_KHR || result==VK_SUBOPTIMAL_KHR) dirty=true;
        else check(result,"vkQueuePresentKHR");
    }
    if(capture) {
        VK_CHECK(vkWaitForFences(ctx.device,1,&fence,VK_TRUE,UINT64_MAX));
        auto p=static_cast<const uint8_t*>(f.readback.mapped);
        capture->width=size.width; capture->height=size.height;
        capture->rgba.assign(p,p+bytes);
    }
    if(config.temporalAA) {
        previousVP=uniforms.vp[0];
        previousTime=scene.time;
        previousCamera=scene.camera;
        ++historyCount;
    }
    frameIndex=(frameIndex+1)%framesInFlight;
    return true;
}

Renderer::Renderer(RendererConfig config,Window* window) :impl(std::make_unique<Impl>(config,window)) {}
Renderer::~Renderer()=default;
bool Renderer::render(const Scene& scene,Image* capture,const Canvas* overlay) {return impl->render(scene,capture,overlay);}
void Renderer::resize(Size target) {
    if(impl->window) impl->window->resize(target);
    else impl->config.size=target;
}
void Renderer::resetHistory() {impl->historyCount=0;}
void Renderer::wait() {
    VK_CHECK(vkDeviceWaitIdle(impl->ctx.device));
    for(unsigned i=0;i<framesInFlight;++i)
        impl->resolve(impl->frames[(impl->frameIndex+i)%framesInFlight]);
}
std::optional<FrameTimings> Renderer::nextTiming() {
    auto& queue=impl->completed;
    if(queue.empty()) return {};
    auto sample=queue.front();
    queue.pop_front();
    return sample;
}
std::string_view Renderer::deviceName() const {return impl->ctx.properties.deviceName;}
const RenderStats& Renderer::stats() const {return impl->stats;}
uint32_t Renderer::validationErrors() const {return impl->ctx.errors.load();}
} // namespace runeal
