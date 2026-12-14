#pragma once
#include "resources.hpp"

namespace runeal::vk {

// One timestamp range per frame-in-flight. The caller reads it only after
// the existing frame fence has signalled, never in the submission path.
class Timestamps {
public:
    static constexpr uint32_t count=9;
    void create(const Context& ctx) {
        uint32_t families=0;
        vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical,&families,nullptr);
        std::vector<VkQueueFamilyProperties> info(families);
        vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical,&families,info.data());
        unsigned bits=info.at(ctx.family).timestampValidBits;
        if(!bits) return;
        mask=UINT64_MAX>>(64u-bits);
        milliseconds=double(ctx.properties.limits.timestampPeriod)*1e-6;
        VkQueryPoolCreateInfo create{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        create.queryType=VK_QUERY_TYPE_TIMESTAMP;
        create.queryCount=count;
        VK_CHECK(vkCreateQueryPool(ctx.device,&create,nullptr,pool.put(ctx.device)));
    }
    void begin(VkCommandBuffer cmd) const {
        if(!pool) return;
        vkCmdResetQueryPool(cmd,pool,0,count);
        vkCmdWriteTimestamp2(cmd,VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT,pool,0);
    }
    void mark(VkCommandBuffer cmd,uint32_t index) const {
        if(pool) vkCmdWriteTimestamp2(cmd,VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,pool,index);
    }
    bool read(VkDevice device,std::array<double,count-1>& stages) const {
        if(!pool) return false;
        uint64_t times[count];
        VK_CHECK(vkGetQueryPoolResults(device,pool,0,count,sizeof(times),times,sizeof(uint64_t),
                                       VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT));
        for(size_t i=0;i<stages.size();i++) stages[i]=double((times[i+1]-times[i])&mask)*milliseconds;
        return true;
    }
private:
    Owned<VkQueryPool,vkDestroyQueryPool> pool;
    double milliseconds{};
    uint64_t mask{};
};
} // namespace runeal::vk
