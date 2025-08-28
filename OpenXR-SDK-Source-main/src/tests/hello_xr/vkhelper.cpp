#include "vkhelper.h"
#include <optional>

PFN_vkCmdBuildAccelerationStructuresKHR my_vkCmdBuildAccelerationStructuresKHR;
PFN_vkBuildAccelerationStructuresKHR my_vkBuildAccelerationStructuresKHR;
PFN_vkCreateAccelerationStructureKHR my_vkCreateAccelerationStructureKHR;
PFN_vkDestroyAccelerationStructureKHR my_vkDestroyAccelerationStructureKHR;
PFN_vkGetAccelerationStructureBuildSizesKHR my_vkGetAccelerationStructureBuildSizesKHR;
PFN_vkGetAccelerationStructureDeviceAddressKHR my_vkGetAccelerationStructureDeviceAddressKHR;
PFN_vkCmdTraceRaysKHR my_vkCmdTraceRaysKHR;
PFN_vkGetRayTracingShaderGroupHandlesKHR my_vkGetRayTracingShaderGroupHandlesKHR;
PFN_vkCreateRayTracingPipelinesKHR my_vkCreateRayTracingPipelinesKHR;

PFN_vkGetPhysicalDeviceProperties2 my_vkGetPhysicalDeviceProperties2;
PFN_vkGetPhysicalDeviceFeatures2 my_vkGetPhysicalDeviceFeatures2;
PFN_vkGetBufferDeviceAddress my_vkGetBufferDeviceAddress;

namespace {
uint32_t findMemoryTypeIndex(VkPhysicalDevice physicalDevice, uint32_t typeIndexFilter,
                             VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memoryProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);
#if 0
    LOG_VAR(memoryProperties.memoryHeapCount);
    for (uint32_t i = 0; i < memoryProperties.memoryHeapCount; i++) {
        LOG_VAR(i);
        LOG_VAR(memoryProperties.memoryHeaps[i].flags);
        LOG_VAR(memoryProperties.memoryHeaps[i].size);
    }
    LOG_VAR(memoryProperties.memoryTypeCount);
#endif
    for (uint32_t i = 0; i < memoryProperties.memoryTypeCount; i++) {
#if 0
        LOG_VAR(i);
        LOG_VAR(memoryProperties.memoryTypes[i].heapIndex);
        LOG_VAR(memoryProperties.memoryTypes[i].propertyFlags);
#endif
        if ((typeIndexFilter & (1 << i)) && (properties & memoryProperties.memoryTypes[i].propertyFlags) == properties)
            return i;
    }
    throw std::runtime_error("failed to find suitable memory type");
}

VkDeviceMemory allocateMemory(VkDevice logicalDevice, VkDeviceSize memsize, uint32_t memoryTypeIndex,
                              VkMemoryAllocateFlags flags) {
    VkMemoryAllocateFlagsInfo memoryAllocateFlagsInfo{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, 0,
                                                      VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
    VkMemoryAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &memoryAllocateFlagsInfo, memsize,
                                      memoryTypeIndex};

    VkDeviceMemory allocatedMemory;
    if (vkAllocateMemory(logicalDevice, &allocateInfo, nullptr, &allocatedMemory) != VK_SUCCESS)
        throw std::runtime_error("failed to allocate vertex memory");
    return allocatedMemory;
}
}  // namespace

AccelerationStructure createAS(VkPhysicalDevice physicalDevice, VkDevice device, VkAccelerationStructureTypeKHR type,
                               VkAccelerationStructureBuildSizesInfoKHR const &buildSizeInfo) {
    AccelerationStructure ret;
    ret.physicalDevice = physicalDevice;
    ret.device = device;

    //
    VkBufferCreateInfo bufferCI{
        VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        0,
        {},
        buildSizeInfo.accelerationStructureSize,
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_SHARING_MODE_EXCLUSIVE};

    CHECK_VK_RESULT(vkCreateBuffer(device, &bufferCI, nullptr, &ret.buffer));

    VkMemoryRequirements bufferMemoryRequirements;
    vkGetBufferMemoryRequirements(device, ret.buffer, &bufferMemoryRequirements);

    auto memoryTypeIndex = findMemoryTypeIndex(physicalDevice, bufferMemoryRequirements.memoryTypeBits,
                                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);  // the index of memory type

    VkMemoryAllocateFlagsInfo memoryAllocateFlagsInfo{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, 0,
                                                      VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
    VkMemoryAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &memoryAllocateFlagsInfo,
                                      bufferMemoryRequirements.size, memoryTypeIndex};
    // VkMemoryAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr,
    //                                   bufferMemoryRequirements.size, memoryTypeIndex};

    CHECK_VK_RESULT(vkAllocateMemory(device, &allocateInfo, nullptr, &ret.memory));
    CHECK_VK_RESULT(vkBindBufferMemory(device, ret.buffer, ret.memory, 0));
    //
    VkAccelerationStructureCreateInfoKHR accelerationStructureCreateInfoKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR,
        0,
        {},
        ret.buffer,
        0,
        buildSizeInfo.accelerationStructureSize,
        type,
    };
    my_vkCreateAccelerationStructureKHR(device, &accelerationStructureCreateInfoKHR, nullptr, &ret.handle);
    return ret;
}
void destroyAS(AccelerationStructure const &as) {
    vkFreeMemory(as.device, as.memory, nullptr);
    vkDestroyBuffer(as.device, as.buffer, nullptr);
    my_vkDestroyAccelerationStructureKHR(as.device, as.handle, nullptr);
}

VkShaderModule createShaderModule(VkDevice logicalDevice, size_t size, void const *data) {
    VkShaderModule ret{};
    VkShaderModuleCreateInfo createInfo{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, size,
                                        reinterpret_cast<const uint32_t *>(data)};

    if (vkCreateShaderModule(logicalDevice, &createInfo, nullptr, &ret) != VK_SUCCESS)
        throw std::runtime_error("failed to create shadermodule");
    return ret;
}
VkShaderModule createShaderModule(VkDevice logicalDevice, std::string const &code) {
    return createShaderModule(logicalDevice, code.size(), code.data());
}

void createBuffer(VkPhysicalDevice physicalDevice, VkDevice logicalDevice, VkDeviceSize size, VkBufferUsageFlags usage,
                  VkMemoryPropertyFlags properties, VkMemoryAllocateFlags flags, VkBuffer &outBuffer,
                  VkDeviceMemory &outBufferMemory, void const *data) {
    VkBufferCreateInfo createInfo{
        VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, size, usage, VK_SHARING_MODE_EXCLUSIVE,
    };
    if (vkCreateBuffer(logicalDevice, &createInfo, nullptr, &outBuffer) != VK_SUCCESS)
        throw std::runtime_error("failed to create vertex buffer");

    VkMemoryRequirements vertexBufferMemoryRequirements;
    vkGetBufferMemoryRequirements(logicalDevice, outBuffer, &vertexBufferMemoryRequirements);

    // LOG_VAR(vertexBufferMemoryRequirements.size);
    // LOG_VAR(vertexBufferMemoryRequirements.alignment);
    // LOG_VAR(vertexBufferMemoryRequirements.memoryTypeBits); //typebits is the memorytype indices in physical memory
    // properties

    auto memoryTypeIndex = findMemoryTypeIndex(physicalDevice, vertexBufferMemoryRequirements.memoryTypeBits,
                                               properties);  // the index of memory type

    outBufferMemory = allocateMemory(logicalDevice, vertexBufferMemoryRequirements.size, memoryTypeIndex, flags);

    vkBindBufferMemory(logicalDevice, outBuffer, outBufferMemory, 0);

    //mappable buffer only
    if (data) {
        void *dstData;
        CHECK_VK_RESULT(vkMapMemory(logicalDevice, outBufferMemory, 0, size, 0, &dstData))
        memcpy(dstData, data, size);
        vkUnmapMemory(logicalDevice, outBufferMemory);
    }
}

void createImage(VkPhysicalDevice physicalDevice, VkDevice logicalDevice, const VkImageCreateInfo &imageCreateInfo,
                 VkMemoryPropertyFlags properties, VkImage &outImage, VkDeviceMemory &outImageMemory) {
    if (vkCreateImage(logicalDevice, &imageCreateInfo, nullptr, &outImage) != VK_SUCCESS)
        throw std::runtime_error("failed to create image");

    VkMemoryRequirements imageMemoryRequireMents;
    vkGetImageMemoryRequirements(logicalDevice, outImage, &imageMemoryRequireMents);
    // LOG_VAR(imageMemoryRequireMents.size);
    // LOG_VAR(imageMemoryRequireMents.alignment);
    // LOG_VAR(imageMemoryRequireMents.memoryTypeBits);

    auto memoryTypeIndex = findMemoryTypeIndex(physicalDevice, imageMemoryRequireMents.memoryTypeBits, properties);

    outImageMemory = allocateMemory(logicalDevice, imageMemoryRequireMents.size, memoryTypeIndex, {});

    vkBindImageMemory(logicalDevice, outImage, outImageMemory, 0);
}

/*
        Gets the device address from a buffer that's required for some of the buffers used for ray tracing
*/
VkDeviceSize getBufferDeviceAddress(VkDevice device, VkBuffer buffer) {
    VkBufferDeviceAddressInfoKHR bufferDeviceAI{};
    bufferDeviceAI.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    bufferDeviceAI.buffer = buffer;
    return my_vkGetBufferDeviceAddress(device, &bufferDeviceAI);
}

VkCommandPool createCommandPool(VkDevice logicalDevice, uint32_t queueFamilyIndex) {
    VkCommandPool ret;
    VkCommandPoolCreateInfo createInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                       VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, queueFamilyIndex};
    if (vkCreateCommandPool(logicalDevice, &createInfo, nullptr, &ret) != VK_SUCCESS)
        throw std::runtime_error("failed to create command pool");
    return ret;
}

std::vector<VkCommandBuffer> createCommandBuffers(VkDevice logicalDevice, VkCommandPool commandPool, uint32_t count) {
    std::vector<VkCommandBuffer> commandBuffers;
    commandBuffers.resize(count);
    VkCommandBufferAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, commandPool,
                                             VK_COMMAND_BUFFER_LEVEL_PRIMARY, count};
    if (vkAllocateCommandBuffers(logicalDevice, &allocateInfo, commandBuffers.data()) != VK_SUCCESS)
        throw std::runtime_error("failed to create command buffer");

    return commandBuffers;
}

std::vector<VkQueueFamilyProperties> queryQueueFamilyProperties(VkPhysicalDevice physicalDevice) {
    uint32_t queueFamilyPropertyCount;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyPropertyCount, nullptr);
    std::vector<VkQueueFamilyProperties> queueFamilyProperties(queueFamilyPropertyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyPropertyCount, queueFamilyProperties.data());
    return queueFamilyProperties;
}

uint32_t findQueueFamilyIndexByFlag(std::vector<VkQueueFamilyProperties> &queueFamilyProperties, VkQueueFlags flag) {
    std::optional<uint32_t> ret{};
    for (uint32_t i = 0, l = static_cast<uint32_t>(queueFamilyProperties.size()); i < l; ++i) {
        if (queueFamilyProperties[i].queueFlags & flag) {
            ret = i;
            break;
        }
    }
    if (!ret.has_value()) throw std::runtime_error("required queue family not find");
    return ret.value();
}
uint32_t findQueueFamilyIndexPresent(VkPhysicalDevice physicalDevice, uint32_t familyNum, VkSurfaceKHR surface) {
    std::optional<uint32_t> ret{};
    VkBool32 surfaceSupported = false;
    for (uint32_t i = 0; i < familyNum; ++i) {
        vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice, i, surface, &surfaceSupported);
        if (surfaceSupported) {
            ret = i;
            break;
        }
    }
    if (!ret.has_value()) throw std::runtime_error("required present queue family not find");
    return ret.value();
}

void setImageLayout(VkCommandBuffer cmdBuffer, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                    VkImageAspectFlags imageAspectFlags, VkPipelineStageFlags srcStageMask,
                    VkPipelineStageFlags dstStageMask) {
    VkImageSubresourceRange range{imageAspectFlags, 0, 1, 0, 1};
    setImageLayout(cmdBuffer, image, oldLayout, newLayout, range, srcStageMask, dstStageMask);
}
void setImageLayout(VkCommandBuffer cmdbuffer, VkImage image, VkImageLayout oldImageLayout,
                    VkImageLayout newImageLayout, VkImageSubresourceRange subresourceRange,
                    VkPipelineStageFlags srcStageMask, VkPipelineStageFlags dstStageMask) {
    // Create an image barrier object
    VkImageMemoryBarrier imageMemoryBarrier{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .pNext = 0,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
    };

    imageMemoryBarrier.oldLayout = oldImageLayout;
    imageMemoryBarrier.newLayout = newImageLayout;
    imageMemoryBarrier.image = image;
    imageMemoryBarrier.subresourceRange = subresourceRange;

    // Source layouts (old)
    // Source access mask controls actions that have to be finished on the old layout
    // before it will be transitioned to the new layout
    switch (oldImageLayout) {
        case VK_IMAGE_LAYOUT_UNDEFINED:
            // Image layout is undefined (or does not matter)
            // Only valid as initial layout
            // No flags required, listed only for completeness
            imageMemoryBarrier.srcAccessMask = 0;
            break;

        case VK_IMAGE_LAYOUT_PREINITIALIZED:
            // Image is preinitialized
            // Only valid as initial layout for linear images, preserves memory contents
            // Make sure host writes have been finished
            imageMemoryBarrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
            break;

        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            // Image is a color attachment
            // Make sure any writes to the color buffer have been finished
            imageMemoryBarrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            break;

        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            // Image is a depth/stencil attachment
            // Make sure any writes to the depth/stencil buffer have been finished
            imageMemoryBarrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            break;

        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            // Image is a transfer source
            // Make sure any reads from the image have been finished
            imageMemoryBarrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            break;

        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            // Image is a transfer destination
            // Make sure any writes to the image have been finished
            imageMemoryBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            break;

        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            // Image is read by a shader
            // Make sure any shader reads from the image have been finished
            imageMemoryBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            break;
        default:
            // Other source layouts aren't handled (yet)
            break;
    }

    // Target layouts (new)
    // Destination access mask controls the dependency for the new image layout
    switch (newImageLayout) {
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            // Image will be used as a transfer destination
            // Make sure any writes to the image have been finished
            imageMemoryBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            break;

        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            // Image will be used as a transfer source
            // Make sure any reads from the image have been finished
            imageMemoryBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            break;

        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            // Image will be used as a color attachment
            // Make sure any writes to the color buffer have been finished
            imageMemoryBarrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            break;

        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            // Image layout will be used as a depth/stencil attachment
            // Make sure any writes to depth/stencil buffer have been finished
            imageMemoryBarrier.dstAccessMask =
                imageMemoryBarrier.dstAccessMask | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            break;

        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            // Image will be read in a shader (sampler, input attachment)
            // Make sure any writes to the image have been finished
            if (imageMemoryBarrier.srcAccessMask == 0) {
                imageMemoryBarrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
            }
            imageMemoryBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            break;
        default:
            // Other source layouts aren't handled (yet)
            break;
    }

    // Put barrier inside setup command buffer
    vkCmdPipelineBarrier(cmdbuffer, srcStageMask, dstStageMask, 0, 0, nullptr, 0, nullptr, 1, &imageMemoryBarrier);
}

std::vector<VkDescriptorSet> createDescriptorSets(VkDevice logicalDevice, VkDescriptorPool descriptorPool,
                                                  const std::vector<VkDescriptorSetLayout> &descriptorSetLayouts) {
    std::vector<VkDescriptorSet> ret(descriptorSetLayouts.size());
    VkDescriptorSetAllocateInfo allocInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, descriptorPool,
                                          static_cast<uint32_t>(descriptorSetLayouts.size()),
                                          descriptorSetLayouts.data()};
    if (vkAllocateDescriptorSets(logicalDevice, &allocInfo, ret.data()) != VK_SUCCESS)
        throw std::runtime_error("failed to allocate descriptor set");
    return ret;
}