#pragma once

#include <runeal/runtime.hpp>
#include <vulkan/vulkan.h>
#include <atomic>
#include <functional>
#include <string>

namespace runeal::vk {
void check(VkResult result, const char* action);
#define VK_CHECK(expression) ::runeal::vk::check((expression), #expression)

enum class Workload {Graphics,Compute,Trace};
class Context {
public:
    Context(const RendererConfig& config, Window* window, Workload workload=Workload::Graphics);
    ~Context();
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    VkInstance instance{};
    VkDebugUtilsMessengerEXT debug{};
    VkSurfaceKHR surface{};
    VkPhysicalDevice physical{};
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceMemoryProperties memory{};
    VkDevice device{};
    uint32_t family{};
    VkQueue queue{};
    VkCommandPool pool{};
    std::atomic_uint errors{0};
    bool anisotropy = false;
    bool clipDistance = false;
    bool multiDraw = false;

    uint32_t memoryType(uint32_t allowed, VkMemoryPropertyFlags required) const;
    VkCommandBuffer allocateCommand() const;
    void immediate(const std::function<void(VkCommandBuffer)>& record) const;
private:
    void destroy();
    void selectDevice(Workload workload);
};

class Swapchain {
public:
    explicit Swapchain(Context& context) : ctx(context) {}
    ~Swapchain();
    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;
    void rebuild(Size requested,bool vsync);
    VkSwapchainKHR swapchain{};
    VkFormat format{};
    Size size{};
    std::vector<VkImage> images;
    // A semaphore is reusable once the associated image is acquired again.
    std::vector<VkSemaphore> ready;
private:
    Context& ctx;
    void clear();
};
} // namespace runeal::vk
