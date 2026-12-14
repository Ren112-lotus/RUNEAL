#include "context.hpp"
#if RUNEAL_WINDOW
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#endif

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace runeal::vk {
void check(VkResult result,const char* action) {
    if(result!=VK_SUCCESS)
        throw std::runtime_error(std::string(action)+" failed (VkResult "+std::to_string(result)+")");
}
namespace {
VKAPI_ATTR VkBool32 VKAPI_CALL message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT* info,void* user) {
    auto& ctx=*static_cast<Context*>(user);
    if(severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ++ctx.errors;
    std::cerr<<"[Vulkan] "<<info->pMessage<<'\n';
    return VK_FALSE;
}
bool hasExtension(VkPhysicalDevice gpu,const char* name) {
    uint32_t count=0;
    VK_CHECK(vkEnumerateDeviceExtensionProperties(gpu,nullptr,&count,nullptr));
    std::vector<VkExtensionProperties> list(count);
    VK_CHECK(vkEnumerateDeviceExtensionProperties(gpu,nullptr,&count,list.data()));
    return std::any_of(list.begin(),list.end(),[&](const auto& e){return !std::strcmp(name,e.extensionName);});
}
bool hasFeatures(VkPhysicalDevice gpu,VkFormat format,VkFormatFeatureFlags flags) {
    VkFormatProperties props;
    vkGetPhysicalDeviceFormatProperties(gpu,format,&props);
    return (props.optimalTilingFeatures & flags)==flags;
}
}
Context::Context(const RendererConfig& config,Window* window,Workload workload) {
    const bool tracing=workload==Workload::Trace;
    try {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName="Runeal application";
        app.pEngineName="Runeal";
        app.engineVersion=VK_MAKE_VERSION(0,1,0);
        app.apiVersion=VK_API_VERSION_1_3;
        std::vector<const char*> exts, layers;
        if(window) {
#if RUNEAL_WINDOW
            uint32_t n=0;
            auto list=glfwGetRequiredInstanceExtensions(&n);
            if(!list) throw std::runtime_error("GLFW Vulkan surface extensions unavailable");
            exts.insert(exts.end(),list,list+n);
#else
            throw std::runtime_error("Built without GLFW");
#endif
        }
        VkDebugUtilsMessengerCreateInfoEXT debugInfo{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        if(config.validation) {
            layers.push_back("VK_LAYER_KHRONOS_validation");
            exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
            debugInfo.messageSeverity=VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT|
                                      VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            debugInfo.messageType=VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT|
                                  VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT|
                                  VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            debugInfo.pfnUserCallback=message;
            debugInfo.pUserData=this;
        }
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
#ifdef __APPLE__
        exts.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
        info.flags|=VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif
        info.pApplicationInfo=&app;
        info.enabledLayerCount=uint32_t(layers.size()); info.ppEnabledLayerNames=layers.data();
        info.enabledExtensionCount=uint32_t(exts.size()); info.ppEnabledExtensionNames=exts.data();
        if(config.validation) info.pNext=&debugInfo;
        VkResult result=vkCreateInstance(&info,nullptr,&instance);
        if(result==VK_ERROR_LAYER_NOT_PRESENT) throw std::runtime_error("Install VK_LAYER_KHRONOS_validation or disable validation");
        check(result,"vkCreateInstance (Vulkan 1.3 required)");
        if(config.validation) {
            auto fn=reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance,"vkCreateDebugUtilsMessengerEXT"));
            if(!fn) throw std::runtime_error("Missing debug utils");
            VK_CHECK(fn(instance,&debugInfo,nullptr,&debug));
        }
#if RUNEAL_WINDOW
        if(window) VK_CHECK(glfwCreateWindowSurface(instance,window->native(),nullptr,&surface));
#endif
        selectDevice(workload);
        float priority=1;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueCount=1; q.queueFamilyIndex=family; q.pQueuePriorities=&priority;
        VkPhysicalDeviceVulkan13Features v13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        v13.maintenance4=workload!=Workload::Graphics;
        v13.dynamicRendering=VK_TRUE; v13.synchronization2=VK_TRUE;
        VkPhysicalDeviceFeatures features{};
        features.samplerAnisotropy=anisotropy;
        features.shaderClipDistance=clipDistance;
        features.multiDrawIndirect=multiDraw;
        features.drawIndirectFirstInstance=multiDraw;
        exts.clear();
        if(surface) exts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        if(hasExtension(physical,"VK_KHR_portability_subset")) exts.push_back("VK_KHR_portability_subset");
        VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceAccelerationStructureFeaturesKHR acceleration{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
        VkPhysicalDeviceRayQueryFeaturesKHR queries{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
        if(tracing) {
            exts.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
            exts.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
            exts.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
            v13.pNext=&v12;
            v12.pNext=&acceleration;
            acceleration.pNext=&queries;
            v12.bufferDeviceAddress=v12.scalarBlockLayout=VK_TRUE;
            v12.runtimeDescriptorArray=v12.shaderSampledImageArrayNonUniformIndexing=VK_TRUE;
            acceleration.accelerationStructure=queries.rayQuery=VK_TRUE;
        }
        VkDeviceCreateInfo create{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        create.pNext=&v13;
        create.queueCreateInfoCount=1; create.pQueueCreateInfos=&q;
        create.enabledExtensionCount=uint32_t(exts.size()); create.ppEnabledExtensionNames=exts.data();
        create.pEnabledFeatures=&features;
        VK_CHECK(vkCreateDevice(physical,&create,nullptr,&device));
        vkGetDeviceQueue(device,family,0,&queue);
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex=family;
        VK_CHECK(vkCreateCommandPool(device,&poolInfo,nullptr,&pool));
    } catch(...) { destroy(); throw; }
}
void Context::selectDevice(Workload workload) {
    const bool tracing=workload==Workload::Trace;
    uint32_t n=0;
    VK_CHECK(vkEnumeratePhysicalDevices(instance,&n,nullptr));
    std::vector<VkPhysicalDevice> devices(n);
    if(n) VK_CHECK(vkEnumeratePhysicalDevices(instance,&n,devices.data()));
    int best=-1;
    for(auto gpu:devices) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(gpu,&props);
        if(props.apiVersion<VK_API_VERSION_1_3) continue;
        VkPhysicalDeviceVulkan13Features v13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&v13};
        vkGetPhysicalDeviceFeatures2(gpu,&features);
        if(workload!=Workload::Graphics && !v13.maintenance4) continue;
        if(!v13.dynamicRendering || !v13.synchronization2) continue;
        if(surface && !hasExtension(gpu,VK_KHR_SWAPCHAIN_EXTENSION_NAME)) continue;
        if(tracing) {
            if(!hasExtension(gpu,VK_KHR_RAY_QUERY_EXTENSION_NAME) ||
               !hasExtension(gpu,VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) ||
               !hasExtension(gpu,VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME)) continue;
            VkPhysicalDeviceRayQueryFeaturesKHR queries{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
            VkPhysicalDeviceAccelerationStructureFeaturesKHR acceleration{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR,&queries};
            VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,&acceleration};
            features.pNext=&v12;
            vkGetPhysicalDeviceFeatures2(gpu,&features);
            if(!v12.bufferDeviceAddress || !v12.scalarBlockLayout || !v12.runtimeDescriptorArray ||
                !v12.shaderSampledImageArrayNonUniformIndexing || !queries.rayQuery || !acceleration.accelerationStructure)
                continue;
        }
        constexpr auto sample=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        constexpr auto linear=VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        constexpr auto blit=VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;
        constexpr auto color=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;
        if(!hasFeatures(gpu,VK_FORMAT_D32_SFLOAT,sample|VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) ||
           !hasFeatures(gpu,VK_FORMAT_R16G16B16A16_SFLOAT,sample|linear|blit|color) ||
           !hasFeatures(gpu,VK_FORMAT_R8G8B8A8_UNORM,sample|linear|blit|color)) continue;
        uint32_t count=0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,nullptr);
        std::vector<VkQueueFamilyProperties> queues(count);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,queues.data());
        for(uint32_t i=0;i<count;++i) {
            if(!(queues[i].queueFlags&VK_QUEUE_GRAPHICS_BIT)) continue;
            if(workload!=Workload::Graphics && !(queues[i].queueFlags&VK_QUEUE_COMPUTE_BIT)) continue;
            if(surface) {
                VkBool32 present=false;
                VK_CHECK(vkGetPhysicalDeviceSurfaceSupportKHR(gpu,i,surface,&present));
                if(!present) continue;
            }
            int score=props.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 300 :
                      props.deviceType==VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 200 :
                      props.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 100;
            if(score>best) {
                best=score; physical=gpu; family=i; properties=props;
                anisotropy=features.features.samplerAnisotropy;
                clipDistance=workload==Workload::Graphics && features.features.shaderClipDistance;
                multiDraw=workload==Workload::Graphics && features.features.multiDrawIndirect &&
                          features.features.drawIndirectFirstInstance && props.limits.maxDrawIndirectCount>1;
            }
            break;
        }
    }
    if(!physical && tracing) throw std::runtime_error("Path tracing requires Vulkan 1.3, VK_KHR_ray_query, acceleration structures and non-uniform texture indexing");
    if(!physical) throw std::runtime_error("No compatible Vulkan 1.3 device (dynamicRendering, synchronization2, D32, RGBA16F required)");
    vkGetPhysicalDeviceMemoryProperties(physical,&memory);
}
uint32_t Context::memoryType(uint32_t allowed,VkMemoryPropertyFlags flags) const {
    for(uint32_t i=0;i<memory.memoryTypeCount;i++)
        if((allowed&(1u<<i)) && (memory.memoryTypes[i].propertyFlags&flags)==flags) return i;
    throw std::runtime_error("No compatible Vulkan memory type");
}
VkCommandBuffer Context::allocateCommand() const {
    VkCommandBufferAllocateInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    info.commandPool=pool; info.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; info.commandBufferCount=1;
    VkCommandBuffer command;
    VK_CHECK(vkAllocateCommandBuffers(device,&info,&command));
    return command;
}
void Context::immediate(const std::function<void(VkCommandBuffer)>& record) const {
    auto cmd=allocateCommand();
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd,&begin));
    record(cmd);
    VK_CHECK(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount=1; submit.pCommandBuffers=&cmd;
    VK_CHECK(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE));
    VK_CHECK(vkQueueWaitIdle(queue));
    vkFreeCommandBuffers(device,pool,1,&cmd);
}
void Context::destroy() {
    if(device) {
        vkDestroyCommandPool(device,pool,nullptr);
        vkDestroyDevice(device,nullptr);
    }
    if(surface) vkDestroySurfaceKHR(instance,surface,nullptr);
    if(debug) {
        auto fn=reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance,"vkDestroyDebugUtilsMessengerEXT"));
        if(fn) fn(instance,debug,nullptr);
    }
    if(instance) vkDestroyInstance(instance,nullptr);
}
Context::~Context() { destroy(); }
void Swapchain::clear() {
    for(auto s:ready) vkDestroySemaphore(ctx.device,s,nullptr);
    ready.clear(); images.clear();
    if(swapchain) vkDestroySwapchainKHR(ctx.device,swapchain,nullptr);
    swapchain=VK_NULL_HANDLE;
}
Swapchain::~Swapchain() {clear();}
void Swapchain::rebuild(Size requested,bool vsync) {
    clear();
    VkSurfaceCapabilitiesKHR caps;
    VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(ctx.physical,ctx.surface,&caps));
    if(!(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_DST_BIT))
        throw std::runtime_error("Window surface does not support transfer destination");
    if(caps.currentExtent.width!=UINT32_MAX) size={caps.currentExtent.width,caps.currentExtent.height};
    else size={std::clamp(requested.width,caps.minImageExtent.width,caps.maxImageExtent.width),
               std::clamp(requested.height,caps.minImageExtent.height,caps.maxImageExtent.height)};
    uint32_t count=0;
    VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physical,ctx.surface,&count,nullptr));
    std::vector<VkSurfaceFormatKHR> formats(count);
    if(count) VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physical,ctx.surface,&count,formats.data()));
    format=VK_FORMAT_UNDEFINED;
    for(auto f:formats) {
        if(f.colorSpace!=VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) continue;
        if(f.format!=VK_FORMAT_B8G8R8A8_UNORM && f.format!=VK_FORMAT_R8G8B8A8_UNORM &&
           f.format!=VK_FORMAT_B8G8R8A8_SRGB && f.format!=VK_FORMAT_R8G8B8A8_SRGB) continue;
        if(!hasFeatures(ctx.physical,f.format,VK_FORMAT_FEATURE_BLIT_DST_BIT)) continue;
        format=f.format;
        if(format==VK_FORMAT_B8G8R8A8_UNORM || format==VK_FORMAT_R8G8B8A8_UNORM) break;
    }
    if(format==VK_FORMAT_UNDEFINED) throw std::runtime_error("Window has no suitable RGBA8/BGRA8 surface format");
    VkPresentModeKHR mode=VK_PRESENT_MODE_FIFO_KHR;
    if(!vsync) {
        VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(ctx.physical,ctx.surface,&count,nullptr));
        std::vector<VkPresentModeKHR> modes(count);
        VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(ctx.physical,ctx.surface,&count,modes.data()));
        for(auto m:modes) {
            if(m==VK_PRESENT_MODE_IMMEDIATE_KHR) mode=m;
            if(m==VK_PRESENT_MODE_MAILBOX_KHR) { mode=m; break; }
        }
    }
    VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface=ctx.surface;
    info.minImageCount=caps.minImageCount+1;
    if(caps.maxImageCount) info.minImageCount=std::min(info.minImageCount,caps.maxImageCount);
    info.imageFormat=format; info.imageColorSpace=VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    info.imageExtent={size.width,size.height}; info.imageArrayLayers=1;
    info.imageUsage=VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    info.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform=caps.currentTransform;
    info.compositeAlpha=static_cast<VkCompositeAlphaFlagBitsKHR>(caps.supportedCompositeAlpha&-caps.supportedCompositeAlpha);
    info.presentMode=mode; info.clipped=VK_TRUE;
    VK_CHECK(vkCreateSwapchainKHR(ctx.device,&info,nullptr,&swapchain));
    VK_CHECK(vkGetSwapchainImagesKHR(ctx.device,swapchain,&count,nullptr));
    images.resize(count);
    VK_CHECK(vkGetSwapchainImagesKHR(ctx.device,swapchain,&count,images.data()));
    ready.resize(count);
    VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for(auto& s:ready) VK_CHECK(vkCreateSemaphore(ctx.device,&sem,nullptr,&s));
}
} // namespace runeal::vk
