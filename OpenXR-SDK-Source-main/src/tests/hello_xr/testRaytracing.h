#pragma once
#include <external/glm/ext.hpp>
#include <external/glm/glm.hpp>

#include "vkhelper.h"

#define FRAMES_IN_FLIGHT 2

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
};

struct Material{
    glm::vec3 color;
    float metallic;
    float roughness;
};
struct MeshData {
    uint64_t vertexBufferDeviceAddress;
    uint64_t pad0;
    glm::vec3 color;
    float metallic;
    float roughness;
    float padding[3];
};

struct TLAS {
    // instances
    VkBuffer instancesBuffer;
    VkDeviceMemory instancesBufferMemory;

    // mesh data
    VkBuffer meshDataBuffer;
    VkDeviceMemory meshDataBufferMemory;

    //
    AccelerationStructure as;
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    // AABB aabb;

    VkDevice device{VK_NULL_HANDLE};
    VkPhysicalDevice physicalDevice;

    VkBuffer indexBuffer{VK_NULL_HANDLE};
    VkDeviceMemory indexBufferMemory;

    VkBuffer vertexBuffer{VK_NULL_HANDLE};
    VkDeviceMemory vertexBufferMemory;

    VkBuffer transformBuffer{VK_NULL_HANDLE};
    VkDeviceMemory transformBufferMemory;

    AccelerationStructure blas;

    Material* material;

    Mesh() {}
    ~Mesh() {
        if (device == VK_NULL_HANDLE) return;

        auto destroyBuffer = [&](VkBuffer buffer, VkDeviceMemory memory) {
            if (buffer != VK_NULL_HANDLE) {
                vkFreeMemory(device, memory, 0);
                vkDestroyBuffer(device, buffer, 0);
            }
        };
        destroyBuffer(indexBuffer, indexBufferMemory);
        destroyBuffer(vertexBuffer, vertexBufferMemory);
        destroyBuffer(transformBuffer, transformBufferMemory);
        destroyAS(blas);
    }
    void LoadObj(std::string const &file);

    void Upload(VkPhysicalDevice physicalDevice_, VkDevice device_, VkCommandBuffer cmdBuffer, VkQueue queue);

    void CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties,
                      VkMemoryAllocateFlags flags, VkBuffer &outBuffer, VkDeviceMemory &outBufferMemory,
                      void const *data);

    void CreateBLAS(VkCommandBuffer cmdBuffer, VkQueue queue);
};
struct UBOMeshAttribute {
    glm::mat4 model;
    glm::vec3 baseColor;
};

struct MeshView {
    Mesh *mesh;

    UBOMeshAttribute uboMeshAttribute;

    VkBuffer transformBuffer{VK_NULL_HANDLE};
    VkDeviceMemory transformBufferMemory;
    VkDescriptorSet descriptorSet; //transform descriptor set
};

struct Scene {
    std::vector<MeshView> meshViews;
    TLAS tlas;
};

struct RenderImage {
    struct UBOCamera {
        glm::mat4 view;
        glm::mat4 projection;
        int vertexSize;
        int frame;
    } uboCamera;

    glm::quat cameraRot{};
    glm::vec3 cameraPos{};
    int width;
    int height;

    VkPhysicalDevice physicalDevice;
    VkDevice device;

    VkBuffer uboCameraBuffer;
    VkDeviceMemory uboCameraBufferMemory;

    VkDescriptorSet descriptorSet; //camera desccriptor set

    RenderImage() {}
    ~RenderImage() {
        auto destroyBuffer = [&](VkBuffer buffer, VkDeviceMemory memory) {
            if (buffer != VK_NULL_HANDLE) {
                vkFreeMemory(device, memory, 0);
                vkDestroyBuffer(device, buffer, 0);
            }
        };

        destroyBuffer(uboCameraBuffer, uboCameraBufferMemory);
    }
    void Init(VkPhysicalDevice physicalDevice, VkDevice device, VkDescriptorPool pool, VkDescriptorSetLayout layout,
              int width, int height);
    void SetCameraPos(XrPosef const &pose);
    void UpdateCamera();
    void CreateStorageImage();
};

class TestRayTracing {
    VkPhysicalDevice m_vkPhysicalDevice{VK_NULL_HANDLE};
    VkDevice m_vkDevice{VK_NULL_HANDLE};

    VkPhysicalDeviceRayTracingPipelinePropertiesKHR m_rayTracingPipelinePropertiesKHR{};

    VkDescriptorSetLayout m_descriptorSetLayout0;  // as
    VkDescriptorSetLayout m_descriptorSetLayout1;  // camera
    VkDescriptorSetLayout m_descriptorSetLayout2;  // model

    VkDescriptorSet m_descriptorSet;  // descriptor set 0

    VkPipelineLayout m_pipelineLayout;
    VkPipeline m_pipeline;

    VkBuffer raygenSBTBuffer;
    VkDeviceMemory raygenSBTBufferMemory;
    VkBuffer missSBTBuffer;
    VkDeviceMemory missSBTBufferMemory;
    VkBuffer hitSBTBuffer;
    VkDeviceMemory hitSBTBufferMemory;

    VkCommandPool m_commandPool;

    VkDescriptorPool m_defaultDescriptorPool;

    VkCommandBuffer m_defaultCmdBuffer;
    VkQueue m_defaultQueue;

    std::vector<Material> m_materials;
    std::vector<std::unique_ptr<Mesh>> m_meshes;

    Scene scene;

    VkImage envImage;
    VkImageView envImageView;
    VkDeviceMemory envImageMemory;

    VkSampler m_defaultSampler;

    std::vector<std::unique_ptr<RenderImage>> m_renderImages;

    VkRenderPass m_renderPass;

    void CreateSamplers();

    void CreateRenderPass();

    void CreatePipeline();

    void CreateTopAS();

    void CreateDescriptorSet();

    void CreateEnvImage();

    void loadImageFromFile(const char *file, VkImage &image, VkImageView &imageView, VkDeviceMemory &imageMemory);

public:
    TestRayTracing() {}
    ~TestRayTracing();

    void Init(VkPhysicalDevice physicalDevice, VkDevice device);

    void AddRenderImage(int width, int height);

    RenderImage *GetRenderImage(int index) const { return m_renderImages.at(index).get(); }

    void SetCameraPos(XrPosef const &pose, int viewIndex);
    void RecordCommandBuffer(VkCommandBuffer cmdBuffer, int viewIndex);
};