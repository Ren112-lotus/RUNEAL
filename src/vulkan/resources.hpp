#pragma once
#include "context.hpp"
#include <utility>

namespace runeal::vk {

template<class T,auto Destroy> class Owned {
public:
    Owned() = default;
    ~Owned() { reset(); }
    Owned(const Owned&) = delete;
    Owned& operator=(const Owned&) = delete;
    Owned(Owned&& other) noexcept { swap(other); }
    Owned& operator=(Owned&& other) noexcept {
        if(this!=&other) { reset(); swap(other); }
        return *this;
    }
    operator T() const {return handle;}
    T* put(VkDevice device) {
        reset(); owner=device; return &handle;
    }
    void reset() {
        if(handle) Destroy(owner,handle,nullptr);
        handle=VK_NULL_HANDLE;
    }
private:
    VkDevice owner{};
    T handle{};
    void swap(Owned& other) {
        std::swap(owner,other.owner); std::swap(handle,other.handle);
    }
};
using Pipeline=Owned<VkPipeline,vkDestroyPipeline>;
using PipelineLayout=Owned<VkPipelineLayout,vkDestroyPipelineLayout>;
using DescriptorPool=Owned<VkDescriptorPool,vkDestroyDescriptorPool>;
using DescriptorLayout=Owned<VkDescriptorSetLayout,vkDestroyDescriptorSetLayout>;
using Sampler=Owned<VkSampler,vkDestroySampler>;
using Fence=Owned<VkFence,vkDestroyFence>;
using Semaphore=Owned<VkSemaphore,vkDestroySemaphore>;

struct Buffer {
    Buffer()=default;
    Buffer(const Buffer&)=delete;
    Buffer& operator=(const Buffer&)=delete;
    ~Buffer() {reset();}
    void reset();
    VkDeviceAddress address() const;
    void create(const Context& ctx, VkDeviceSize size, VkBufferUsageFlags usage, bool host=true);
    void upload(const Context& ctx, const void* data, VkDeviceSize size, VkBufferUsageFlags usage);
    void upload(const Context& ctx, std::span<const std::span<const std::byte>> chunks, VkBufferUsageFlags usage);
    VkDevice device{};
    VkBuffer handle{};
    VkDeviceMemory memory{};
    VkDeviceSize size{};
    void* mapped{};
};

constexpr VkFormat hdrFormat=VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat depthFormat=VK_FORMAT_D32_SFLOAT;
constexpr VkFormat ldrFormat=VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkImageLayout sampled=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
constexpr VkImageLayout colorWrite=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
constexpr VkImageLayout depthWrite=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
constexpr VkImageLayout copySrc=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
constexpr VkImageLayout copyDst=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
constexpr VkImageLayout present=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
void transition(VkCommandBuffer cmd,VkImage image,VkImageLayout from,VkImageLayout to,
    VkImageAspectFlags aspect=VK_IMAGE_ASPECT_COLOR_BIT,uint32_t mip=0,uint32_t count=1,uint32_t layers=1);
void blit(VkCommandBuffer cmd,VkImage src,VkImage dst,Size from,Size to,uint32_t srcMip=0,uint32_t dstMip=0,
          uint32_t layers=1);

struct Texture {
    void create(const Context& ctx,Size extent,VkFormat format,VkImageUsageFlags usage,
                uint32_t levels=1,uint32_t arrayLayers=1);
    void target(const Context& ctx,Size extent,VkFormat format,bool mips=false);
    void upload(const Context& ctx,const Image& pixels);
    void upload(const Context& ctx,const EnvironmentMap& panorama);
    void set(VkCommandBuffer cmd,VkImageLayout next);
    void mipmaps(VkCommandBuffer cmd);
    void reset();
    VkImageView attachment() const {return levels>1 ? VkImageView(base) : VkImageView(view);}
    Owned<VkDeviceMemory,vkFreeMemory> memory;
    Owned<VkImage,vkDestroyImage> image;
    Owned<VkImageView,vkDestroyImageView> view,base;
    Size size;
    VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageAspectFlags aspect{};
    uint32_t levels{},layers=1;
};

Sampler sampler(const Context& ctx,VkSamplerAddressMode mode,bool nearest=false,
                bool comparison=false,bool anisotropic=false,bool wrapLongitude=false);
Pipeline computePipeline(const Context& ctx,VkPipelineLayout layout,std::span<const uint32_t> shader);
enum class Coverage { Normal, WriteDepth, ShadeEqual };
Pipeline pipeline(const Context& ctx,VkPipelineLayout layout,std::span<const uint32_t> vertex,
                  std::span<const uint32_t> fragment,VkFormat color,bool depth,bool geometry,
                  bool shadow=false,bool transparent=false,Coverage coverage=Coverage::Normal);
void beginPass(VkCommandBuffer cmd,Texture* color,Texture* depth,bool shadow=false,bool preserve=false);
void endPass(VkCommandBuffer cmd);
} // namespace runeal::vk
