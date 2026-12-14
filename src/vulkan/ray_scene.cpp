#include "ray_scene.hpp"
#include "waves.hpp"
#include "trace/shared.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <stdexcept>

namespace runeal::vk {
using namespace tracing;
namespace {
constexpr auto addressUsage=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
constexpr auto buildInput=addressUsage|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
template<class T> T function(Context& ctx,const char* name) {
    auto ptr=reinterpret_cast<T>(vkGetDeviceProcAddr(ctx.device,name));
    if(!ptr) throw std::runtime_error(std::string("Missing Vulkan function ")+name);
    return ptr;
}
struct alignas(16) RayObject {
    VkDeviceAddress vertices,indices;
    uint32_t material,flags;
    float area,pad;
    vec4 tint;
};
static_assert(sizeof(RayObject)==48 && sizeof(RayMaterial)==128 && sizeof(Vertex)==56);
struct MeshRange {
    size_t start,offset;
    uint32_t count,faces;
    VkDeviceAddress blas{};
};

} // namespace

RayFunctions::RayFunctions(Context& context):ctx(context) {
    create=function<PFN_vkCreateAccelerationStructureKHR>(ctx,"vkCreateAccelerationStructureKHR");
    destroy=function<PFN_vkDestroyAccelerationStructureKHR>(ctx,"vkDestroyAccelerationStructureKHR");
    sizes=function<PFN_vkGetAccelerationStructureBuildSizesKHR>(ctx,"vkGetAccelerationStructureBuildSizesKHR");
    address=function<PFN_vkGetAccelerationStructureDeviceAddressKHR>(ctx,"vkGetAccelerationStructureDeviceAddressKHR");
    build=function<PFN_vkCmdBuildAccelerationStructuresKHR>(ctx,"vkCmdBuildAccelerationStructuresKHR");
    VkPhysicalDeviceAccelerationStructurePropertiesKHR limits{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&limits};
    vkGetPhysicalDeviceProperties2(ctx.physical,&props);
    scratchAlignment=limits.minAccelerationStructureScratchOffsetAlignment;
}
Acceleration::~Acceleration() {
    if(handle) api.destroy(api.ctx.device,handle,nullptr);
}
void Acceleration::build(VkAccelerationStructureTypeKHR type,const VkAccelerationStructureGeometryKHR& geometry,
                         uint32_t primitiveCount,Buffer& scratch) {
    const auto& ctx=api.ctx;
    VkAccelerationStructureBuildGeometryInfoKHR info{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    info.type=type;
    info.mode=VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    info.geometryCount=1;
    info.pGeometries=&geometry;
    VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    api.sizes(ctx.device,VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,&info,&primitiveCount,&sizes);
    backing.create(ctx,sizes.accelerationStructureSize,addressUsage|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,false);
    VkAccelerationStructureCreateInfoKHR create{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    create.type=type;
    create.size=sizes.accelerationStructureSize;
    create.buffer=backing.handle;
    VK_CHECK(api.create(ctx.device,&create,nullptr,&handle));
    VkDeviceSize mask=api.scratchAlignment-1;
    VkDeviceSize needed=sizes.buildScratchSize+mask;
    if(scratch.size<needed || !scratch.handle)
        scratch.create(ctx,std::max<VkDeviceSize>(65536,std::bit_ceil(needed)),addressUsage|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,false);
    info.dstAccelerationStructure=handle;
    info.scratchData.deviceAddress=(scratch.address()+mask)&~mask;
    VkAccelerationStructureBuildRangeInfoKHR range{primitiveCount,0,0,0};
    const auto* ranges=&range;
    ctx.immediate([&](VkCommandBuffer cmd) {
        api.build(cmd,1,&info,&ranges);
        VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        barrier.srcStageMask=VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        barrier.srcAccessMask=VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        barrier.dstStageMask=VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR|VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        barrier.dstAccessMask=VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR|VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        VkDependencyInfo deps{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        deps.memoryBarrierCount=1;
        deps.pMemoryBarriers=&barrier;
        vkCmdPipelineBarrier2(cmd,&deps);
    });
    VkAccelerationStructureDeviceAddressInfoKHR location{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
    location.accelerationStructure=handle;
    address=api.address(ctx.device,&location);
}

RayScene::RayScene(const RayFunctions& api,const Scene& scene,WaterPass& water):top(api) {
    const auto& ctx=api.ctx;
    auto list=tracing::gather(scene,lights);
    water.alignFloating(ctx,scene,list);
    std::map<std::pair<uint32_t,uint32_t>,MeshRange> ranges;
    auto key=[](const Model& m){return std::pair{m.mesh.index,m.skin.index};};
    if(list.size()>=1u<<24) throw std::length_error("Too many TLAS instances");
    std::vector<Vertex> points;
    std::vector<uint32_t> elements;
    for(auto& item:list) {
        auto& m=item.model;
        if(ranges.contains(key(m))) continue;
        auto& mesh=scene.get(m.mesh);
        ranges[key(m)]={points.size(),elements.size(),uint32_t(mesh.vertices.size()),uint32_t(mesh.indices.size()/3)};
        if(m.skin) {
            auto transformed=posed(scene,mesh,m.skin);
            points.insert(points.end(),transformed.begin(),transformed.end());
        } else points.insert(points.end(),mesh.vertices.begin(),mesh.vertices.end());
        elements.insert(elements.end(),mesh.indices.begin(),mesh.indices.end());
    }
    vertices.upload(ctx,points.data(),points.size()*sizeof(Vertex),buildInput|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    indices.upload(ctx,elements.data(),elements.size()*sizeof(uint32_t),buildInput|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    auto vertexBase=vertices.address();
    auto indexBase=indices.address();
    Buffer scratch;
    for(auto& [id,r]:ranges) {
        VkAccelerationStructureGeometryKHR geometry{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        geometry.geometryType=VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        auto& triangles=geometry.geometry.triangles;
        triangles.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        triangles.vertexFormat=VK_FORMAT_R32G32B32_SFLOAT;
        triangles.vertexData.deviceAddress=vertexBase+r.start*sizeof(Vertex);
        triangles.vertexStride=sizeof(Vertex);
        triangles.maxVertex=r.count-1;
        triangles.indexType=VK_INDEX_TYPE_UINT32;
        triangles.indexData.deviceAddress=indexBase+r.offset*sizeof(uint32_t);
        auto& blas=bottom.emplace_back(std::make_unique<Acceleration>(api));
        blas->build(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,geometry,r.faces,scratch);
        r.blas=blas->address;
    }
    std::vector<RayObject> records;
    std::vector<VkAccelerationStructureInstanceKHR> instances;
    for(const auto& item:list) {
        auto& m=item.model;
        auto& surface=scene.get(m.material);
        auto& r=ranges.at(key(m));
        mat4 transform=m.skin?mat4(1):item.world;
        VkAccelerationStructureInstanceKHR node{};
        for(int i=0;i<3;i++) for(int j=0;j<4;j++) node.transform.matrix[i][j]=transform[j][i];
        node.instanceCustomIndex=uint32_t(records.size());
        node.mask=uint8_t(1|(m.castsShadow?2:0)|(m.reflected?4:0));
        node.flags=VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        if(!surface.blend && surface.alphaCutoff<=0 && surface.transmission<=0)
            node.flags|=VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR;
        node.accelerationStructureReference=r.blas;
        instances.push_back(node);
        records.push_back({vertexBase+r.start*sizeof(Vertex),indexBase+r.offset*sizeof(uint32_t),
                           m.material.index,0,0,0,m.tint});
        stats.triangles+=r.faces;
    }
    stats.instances=uint32_t(instances.size());
    Buffer tlasInput;
    tlasInput.upload(ctx,instances.data(),instances.size()*sizeof(instances[0]),buildInput);
    VkAccelerationStructureGeometryKHR geometry{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    geometry.geometryType=VK_GEOMETRY_TYPE_INSTANCES_KHR;
    geometry.geometry.instances.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    geometry.geometry.instances.data.deviceAddress=tlasInput.address();
    top.build(VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,geometry,stats.instances,scratch);
    auto table=tracing::materials(scene);
    if(records.size()*sizeof(RayObject)>ctx.properties.limits.maxStorageBufferRange ||
       table.size()*sizeof(RayMaterial)>ctx.properties.limits.maxStorageBufferRange)
        throw std::length_error("Ray tracing scene exceeds maximum storage buffer range");
    objects.upload(ctx,records.data(),records.size()*sizeof(RayObject),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    materials.upload(ctx,table.data(),table.size()*sizeof(RayMaterial),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
}
} // namespace runeal::vk
