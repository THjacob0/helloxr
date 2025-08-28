#pragma once
#include "pch.h"
//
#include <sstream>

#include "common.h"

template <class... Args>
void myprint(std::ostream &os, Args &&...args) noexcept {
    ((os << std::forward<Args>(args) << " "), ...);
}

#define MY_THROW(...)                         \
    {                                         \
        std::stringstream ss;                 \
        myprint(ss, __FILE__, __LINE__, ":"); \
        myprint(ss, __VA_ARGS__);             \
        throw std::runtime_error(ss.str());   \
    }

#define CHECK_VK_RESULT(x)                                               \
    {                                                                    \
        auto res = x;                                                    \
        if (res != VK_SUCCESS) MY_THROW(#x " failed, error code:", res); \
    }

struct AccelerationStructure {
    VkPhysicalDevice physicalDevice;
    VkDevice device;

    VkAccelerationStructureKHR handle;
    uint64_t deviceAddress = 0;
    VkDeviceMemory memory;
    VkBuffer buffer;
};

extern PFN_vkCmdBuildAccelerationStructuresKHR my_vkCmdBuildAccelerationStructuresKHR;
extern PFN_vkBuildAccelerationStructuresKHR my_vkBuildAccelerationStructuresKHR;
extern PFN_vkCreateAccelerationStructureKHR my_vkCreateAccelerationStructureKHR;
extern PFN_vkDestroyAccelerationStructureKHR my_vkDestroyAccelerationStructureKHR;
extern PFN_vkGetAccelerationStructureBuildSizesKHR my_vkGetAccelerationStructureBuildSizesKHR;
extern PFN_vkGetAccelerationStructureDeviceAddressKHR my_vkGetAccelerationStructureDeviceAddressKHR;
extern PFN_vkCmdTraceRaysKHR my_vkCmdTraceRaysKHR;
extern PFN_vkGetRayTracingShaderGroupHandlesKHR my_vkGetRayTracingShaderGroupHandlesKHR;
extern PFN_vkCreateRayTracingPipelinesKHR my_vkCreateRayTracingPipelinesKHR;

extern PFN_vkGetPhysicalDeviceProperties2 my_vkGetPhysicalDeviceProperties2;
extern PFN_vkGetPhysicalDeviceFeatures2 my_vkGetPhysicalDeviceFeatures2;
extern PFN_vkGetBufferDeviceAddress my_vkGetBufferDeviceAddress;

AccelerationStructure createAS(VkPhysicalDevice physicalDevice, VkDevice device, VkAccelerationStructureTypeKHR type,
                               VkAccelerationStructureBuildSizesInfoKHR const &buildSizeInfo);

void destroyAS(AccelerationStructure const &as);

VkShaderModule createShaderModule(VkDevice logicalDevice, std::string const &code);

void createBuffer(VkPhysicalDevice physicalDevice, VkDevice logicalDevice, VkDeviceSize size, VkBufferUsageFlags usage,
                  VkMemoryPropertyFlags properties, VkMemoryAllocateFlags flags, VkBuffer &outBuffer,
                  VkDeviceMemory &outBufferMemory, void const *data = nullptr);

void createImage(VkPhysicalDevice physicalDevice, VkDevice logicalDevice, const VkImageCreateInfo &imageCreateInfo,
                 VkMemoryPropertyFlags properties, VkImage &outImage, VkDeviceMemory &outImageMemory);

VkDeviceSize getBufferDeviceAddress(VkDevice device, VkBuffer buffer);

VkCommandPool createCommandPool(VkDevice logicalDevice, uint32_t queueFamilyIndex);

std::vector<VkCommandBuffer> createCommandBuffers(VkDevice logicalDevice, VkCommandPool commandPool, uint32_t count);

std::vector<VkQueueFamilyProperties> queryQueueFamilyProperties(VkPhysicalDevice physicalDevice);

uint32_t findQueueFamilyIndexByFlag(std::vector<VkQueueFamilyProperties> &queueFamilyProperties, VkQueueFlags flag);

uint32_t findQueueFamilyIndexPresent(VkPhysicalDevice physicalDevice, uint32_t familyNum, VkSurfaceKHR surface);

template <typename Func>
void ExecuteCommand(VkCommandBuffer cmdBuffer, VkQueue queue, Func &&func) {
    VkCommandBufferBeginInfo beginInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                       VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    if (vkBeginCommandBuffer(cmdBuffer, &beginInfo) != VK_SUCCESS)
        throw std::runtime_error("failed to begin command buffer");

    func(cmdBuffer);

    vkEndCommandBuffer(cmdBuffer);
    VkSubmitInfo submitInfo{
        VK_STRUCTURE_TYPE_SUBMIT_INFO,
    };
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;
    if (vkQueueSubmit(queue, 1, &submitInfo, 0) != VK_SUCCESS)
        throw std::runtime_error("failed to submit one time commands");
    CHECK_VK_RESULT(vkQueueWaitIdle(queue))
}

void setImageLayout(VkCommandBuffer cmdBuffer, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                    VkImageAspectFlags imageAspectFlags,
                    VkPipelineStageFlags srcStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                    VkPipelineStageFlags dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);

void setImageLayout(VkCommandBuffer cmdbuffer, VkImage image, VkImageLayout oldImageLayout,
                    VkImageLayout newImageLayout, VkImageSubresourceRange subresourceRange,
                    VkPipelineStageFlags srcStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                    VkPipelineStageFlags dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);

std::vector<VkDescriptorSet> createDescriptorSets(VkDevice logicalDevice, VkDescriptorPool descriptorPool,
                                                  const std::vector<VkDescriptorSetLayout> &descriptorSetLayouts);