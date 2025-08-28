#include "testRaytracing.h"

#define TINYOBJLOADER_IMPLEMENTATION
#include <external/tiny_obj_loader.h>

#define STB_IMAGE_IMPLEMENTATION
#include <external/stb_image.h>

#include <fstream>
#include <string>
#include <vector>

VkTransformMatrixKHR ToTransformMatrixKHR(glm::mat4 const &m) {
    auto m2 = glm::transpose(glm::mat4x3(m));
    return *(VkTransformMatrixKHR *)&m2;
}

uint32_t alignedSize(uint32_t value, uint32_t alignment) { return (value + alignment - 1) & ~(alignment - 1); }

std::string readFile(const char *filename) {
    std::fstream file(filename, std::ios::in | std::ios::ate | std::ios::binary);
    if (!file.is_open()) throw std::runtime_error("failed to open file");
    size_t size0 = static_cast<size_t>(file.tellg());
    std::string ret;
    ret.resize(size0);
    file.seekg(0);
    file.read(&ret[0], size0);
    file.close();
    return ret;
}

void Mesh::LoadObj(std::string const &file) {
    tinyobj::ObjReaderConfig reader_config;
    reader_config.triangulate = true;

    tinyobj::ObjReader reader;

    if (!reader.ParseFromFile(file, reader_config)) {
        if (!reader.Error().empty()) {
            fprintf(stderr, "TinyObjReader: %s\n", reader.Error().c_str());
        }
        return;
    }

    if (!reader.Warning().empty()) {
        fprintf(stderr, "TinyObjReader: %s\n", reader.Warning().c_str());
    }

    auto &attrib = reader.GetAttrib();
    auto &shapes = reader.GetShapes();

    // Loop over shapes
    Vertex vert{};
    bool hasNormal = false;
    int begIndex = vertices.size();
    for (size_t s = 0; s < shapes.size(); s++) {
        // Loop over faces(polygon)
        size_t index_offset = 0;
        for (size_t f = 0; f < shapes[s].mesh.num_face_vertices.size(); f++) {
            size_t fv = size_t(shapes[s].mesh.num_face_vertices[f]);

            // Loop over vertices in the face.
            for (size_t v = 0; v < fv; v++) {
                // access to vertex
                tinyobj::index_t idx = shapes[s].mesh.indices[index_offset + v];
                vert.pos[0] = attrib.vertices[3 * size_t(idx.vertex_index) + 0];
                vert.pos[1] = attrib.vertices[3 * size_t(idx.vertex_index) + 1];
                vert.pos[2] = attrib.vertices[3 * size_t(idx.vertex_index) + 2];

                // Check if `normal_index` is zero or positive. negative = no normal data
                if (idx.normal_index >= 0) {
                    vert.normal[0] = attrib.normals[3 * size_t(idx.normal_index) + 0];
                    vert.normal[1] = attrib.normals[3 * size_t(idx.normal_index) + 1];
                    vert.normal[2] = attrib.normals[3 * size_t(idx.normal_index) + 2];
                    hasNormal = true;
                }
                vertices.emplace_back(vert);

                // Check if `texcoord_index` is zero or positive. negative = no texcoord data
                // if (idx.texcoord_index >= 0) {
                //     tinyobj::real_t tx = attrib.texcoords[2 * size_t(idx.texcoord_index) + 0];
                //     tinyobj::real_t ty = attrib.texcoords[2 * size_t(idx.texcoord_index) + 1];
                // }

                // Optional: vertex colors
                // tinyobj::real_t red   = attrib.colors[3*size_t(idx.vertex_index)+0];
                // tinyobj::real_t green = attrib.colors[3*size_t(idx.vertex_index)+1];
                // tinyobj::real_t blue  = attrib.colors[3*size_t(idx.vertex_index)+2];
            }
            index_offset += fv;

            // per-face material
            // shapes[s].mesh.material_ids[f];
        }
    }
    if (!hasNormal) {
        for (int i = begIndex; i < vertices.size(); i += 3) {
            auto e1 = vertices[i + 1].pos - vertices[i].pos;
            auto e2 = vertices[i + 2].pos - vertices[i + 1].pos;
            vertices[i + 2].normal = vertices[i + 1].normal = vertices[i].normal = glm::normalize(glm::cross(e1, e2));
        }
    }
}

void Mesh::Upload(VkPhysicalDevice physicalDevice_, VkDevice device_, VkCommandBuffer cmdBuffer, VkQueue queue) {
    physicalDevice = physicalDevice_;
    device = device_;

    CreateBuffer(sizeof(Vertex) * vertices.size(),
                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                     VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, vertexBuffer, vertexBufferMemory, vertices.data());

    if (!indices.empty())
        CreateBuffer(sizeof(uint32_t) * indices.size(),
                     VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                         VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                         VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, indexBuffer, indexBufferMemory, indices.data());

    VkTransformMatrixKHR transformMatrixKHR = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};

    CreateBuffer(sizeof(VkTransformMatrixKHR),
                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                     VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, transformBuffer, transformBufferMemory, &transformMatrixKHR);
    //
    CreateBLAS(cmdBuffer, queue);
}
void Mesh::CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties,
                        VkMemoryAllocateFlags flags, VkBuffer &outBuffer, VkDeviceMemory &outBufferMemory,
                        void const *data) {
    ::createBuffer(physicalDevice, device, size, usage, properties, flags, outBuffer, outBufferMemory);
    if (data) {
        void *dstData;
        CHECK_VK_RESULT(vkMapMemory(device, outBufferMemory, 0, size, 0, &dstData))
        memcpy(dstData, data, size);
        vkUnmapMemory(device, outBufferMemory);
    }
}
void Mesh::CreateBLAS(VkCommandBuffer cmdBuffer, VkQueue queue) {
    //
    VkAccelerationStructureGeometryKHR accelerationStructureGeometryKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR,
        0,
        VK_GEOMETRY_TYPE_TRIANGLES_KHR,
        {},
        VK_GEOMETRY_OPAQUE_BIT_KHR};

    accelerationStructureGeometryKHR.geometry.triangles = VkAccelerationStructureGeometryTrianglesDataKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR,
        0,
        VK_FORMAT_R32G32B32_SFLOAT,
        {},
        sizeof(Vertex),  // vertex stride
        (uint32_t)vertices.size() - 1,
        // VK_INDEX_TYPE_UINT32,
        VK_INDEX_TYPE_NONE_KHR,
        // getBufferDeviceAddress(logicalDevice, mesh.indexBuffer)
    };
    accelerationStructureGeometryKHR.geometry.triangles.transformData.deviceAddress =
        getBufferDeviceAddress(device, transformBuffer);

    accelerationStructureGeometryKHR.geometry.triangles.vertexData.deviceAddress =
        getBufferDeviceAddress(device, vertexBuffer);

    // 1. describe AS geometries
    VkAccelerationStructureBuildGeometryInfoKHR accelerationStructureBuildGeometryInfoKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR,
        0,
        VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,
        VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR,
        VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR,
        {},
        {},  // mesh.bottomAS.handle,
        1,
        &accelerationStructureGeometryKHR,
    };

    VkAccelerationStructureBuildSizesInfoKHR accelerationStructureBuildSizesInfoKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR,
    };

    // 2. get AS structure build size
    uint32_t triangleCount = vertices.size() / 3;
    my_vkGetAccelerationStructureBuildSizesKHR(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                               &accelerationStructureBuildGeometryInfoKHR, &triangleCount,
                                               &accelerationStructureBuildSizesInfoKHR);

    // 3. create AS structure, not build yet
    blas = createAS(physicalDevice, device, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,
                    accelerationStructureBuildSizesInfoKHR);

    // 4. create scratch buffer
    VkBuffer scratchBuffer;
    VkDeviceMemory scratchBufferMemory;
    CreateBuffer(accelerationStructureBuildSizesInfoKHR.buildScratchSize,
                 VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, scratchBuffer,
                 scratchBufferMemory, 0);

    // 4. build AS
    accelerationStructureBuildGeometryInfoKHR.dstAccelerationStructure = blas.handle;
    accelerationStructureBuildGeometryInfoKHR.scratchData.deviceAddress = getBufferDeviceAddress(device, scratchBuffer);

    VkAccelerationStructureBuildRangeInfoKHR accelerationStructureBuildRangeInfoKHR{
        triangleCount,
    };
    VkAccelerationStructureBuildRangeInfoKHR *accelerationStructureBuildRangeInfoKHRs[]{
        &accelerationStructureBuildRangeInfoKHR};

    ExecuteCommand(cmdBuffer, queue, [&](VkCommandBuffer cmdBuffer_) {
        my_vkCmdBuildAccelerationStructuresKHR(cmdBuffer_, 1, &accelerationStructureBuildGeometryInfoKHR,
                                               accelerationStructureBuildRangeInfoKHRs);
    });

    VkAccelerationStructureDeviceAddressInfoKHR accelerationStructureDeviceAddressInfoKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR, 0, blas.handle};

    //
    blas.deviceAddress =
        my_vkGetAccelerationStructureDeviceAddressKHR(device, &accelerationStructureDeviceAddressInfoKHR);

    // destroy sratch buffer
    vkDestroyBuffer(device, scratchBuffer, nullptr);
    vkFreeMemory(device, scratchBufferMemory, nullptr);
}

void RenderImage::Init(VkPhysicalDevice physicalDevice_, VkDevice device_, VkDescriptorPool pool,
                       VkDescriptorSetLayout layout, int width_, int height_) {
    physicalDevice = physicalDevice_;
    device = device_;
    width = width_;
    height = height_;

    // uboCamera.projInverse
    cameraPos = {0, 0, 10};
    uboCamera.view = glm::lookAt(cameraPos, {0, 0, 0}, {0, 1, 0});
    uboCamera.projection = glm::perspective(glm::radians(60.f), float(width) / height, 0.1f, 100.f);
    // uboCamera.projInverse = glm::inverse(glm::perspective(glm::radians(60.f), float(width) / height, 0.1f, 100.f));
    // uboCamera.viewInverse = glm::inverse(glm::lookAt(glm::vec3{0, 30, 0}, {}, {0, 1, -1}));
    // uboCamera.viewInverse = glm::inverse(glm::lookAt(glm::vec3{0, 10, 0}, {0, 50, 0}, {0, 1, -1}));
    uboCamera.vertexSize = sizeof(Vertex);
    uboCamera.frame = 0;

    //
    createBuffer(physicalDevice, device, sizeof(UBOCamera),
                 VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, {}, uboCameraBuffer,
                 uboCameraBufferMemory, &uboCamera);

    //
    std::vector<VkDescriptorSetLayout> setLayouts{layout};
    descriptorSet = createDescriptorSets(device, pool, setLayouts)[0];

    // write descriptor set
    VkDescriptorBufferInfo uboCameraBufferInfo{uboCameraBuffer, 0, sizeof(UBOCamera)};
    //
    VkWriteDescriptorSet writes[]{
        {
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            0,
            descriptorSet,
            0,
            0,
            1,
            VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            nullptr,
            &uboCameraBufferInfo,
        },
    };
    vkUpdateDescriptorSets(device, std::size(writes), writes, 0, 0);
}
void RenderImage::SetCameraPos(XrPosef const &pose) {
    auto rot = glm::quat(pose.orientation.w, pose.orientation.x, pose.orientation.y, pose.orientation.z);
    auto translation = glm::vec3(pose.position.x, pose.position.y, pose.position.z);

    if (rot != cameraRot || cameraPos != translation) {
        // uboCamera.viewInverse = glm::translate(glm::mat4(1), translation) * glm::mat4_cast(rot);
        uboCamera.view = glm::inverse(glm::translate(glm::mat4(1), translation) * glm::mat4_cast(rot));
        uboCamera.frame = 0;
        cameraRot = rot;
        cameraPos = translation;
    } else
        uboCamera.frame++;
    UpdateCamera();
}
void RenderImage::UpdateCamera() {
    void *dstData;
    CHECK_VK_RESULT(vkMapMemory(device, uboCameraBufferMemory, 0, sizeof(UBOCamera), 0, &dstData));
    memcpy(dstData, &uboCamera, sizeof(UBOCamera));
    vkUnmapMemory(device, uboCameraBufferMemory);
}

//===============
TestRayTracing::~TestRayTracing() {
    //
    auto destroyBuffer = [&](VkBuffer buffer, VkDeviceMemory memory) {
        if (buffer != VK_NULL_HANDLE) {
            vkFreeMemory(m_vkDevice, memory, 0);
            vkDestroyBuffer(m_vkDevice, buffer, 0);
        }
    };
    destroyBuffer(raygenSBTBuffer, raygenSBTBufferMemory);
    destroyBuffer(missSBTBuffer, missSBTBufferMemory);
    destroyBuffer(hitSBTBuffer, hitSBTBufferMemory);

    destroyBuffer(scene.tlas.instancesBuffer, scene.tlas.instancesBufferMemory);
    destroyBuffer(scene.tlas.meshDataBuffer, scene.tlas.meshDataBufferMemory);

    destroyAS(scene.tlas.as);

    vkDestroyImage(m_vkDevice, envImage, nullptr);
    vkDestroyImageView(m_vkDevice, envImageView, nullptr);
    vkFreeMemory(m_vkDevice, envImageMemory, nullptr);

    vkDestroyDescriptorSetLayout(m_vkDevice, m_descriptorSetLayout0, 0);
    vkDestroyDescriptorSetLayout(m_vkDevice, m_descriptorSetLayout1, 0);
    vkDestroyPipelineLayout(m_vkDevice, m_pipelineLayout, 0);
    vkDestroyPipeline(m_vkDevice, m_pipeline, 0);
    vkDestroyDescriptorPool(m_vkDevice, m_defaultDescriptorPool, 0);
    vkDestroyCommandPool(m_vkDevice, m_commandPool, 0);
}

void TestRayTracing::Init(VkPhysicalDevice physicalDevice, VkDevice device) {
    m_vkPhysicalDevice = physicalDevice;
    m_vkDevice = device;

    my_vkCmdBuildAccelerationStructuresKHR = reinterpret_cast<PFN_vkCmdBuildAccelerationStructuresKHR>(
        vkGetDeviceProcAddr(m_vkDevice, "vkCmdBuildAccelerationStructuresKHR"));

    my_vkBuildAccelerationStructuresKHR = reinterpret_cast<PFN_vkBuildAccelerationStructuresKHR>(
        vkGetDeviceProcAddr(m_vkDevice, "vkBuildAccelerationStructuresKHR"));
    my_vkCreateAccelerationStructureKHR = reinterpret_cast<PFN_vkCreateAccelerationStructureKHR>(
        vkGetDeviceProcAddr(m_vkDevice, "vkCreateAccelerationStructureKHR"));
    my_vkDestroyAccelerationStructureKHR = reinterpret_cast<PFN_vkDestroyAccelerationStructureKHR>(
        vkGetDeviceProcAddr(m_vkDevice, "vkDestroyAccelerationStructureKHR"));
    my_vkGetAccelerationStructureBuildSizesKHR = reinterpret_cast<PFN_vkGetAccelerationStructureBuildSizesKHR>(
        vkGetDeviceProcAddr(m_vkDevice, "vkGetAccelerationStructureBuildSizesKHR"));
    my_vkGetAccelerationStructureDeviceAddressKHR = reinterpret_cast<PFN_vkGetAccelerationStructureDeviceAddressKHR>(
        vkGetDeviceProcAddr(m_vkDevice, "vkGetAccelerationStructureDeviceAddressKHR"));
    my_vkCmdTraceRaysKHR =
        reinterpret_cast<PFN_vkCmdTraceRaysKHR>(vkGetDeviceProcAddr(m_vkDevice, "vkCmdTraceRaysKHR"));
    my_vkGetRayTracingShaderGroupHandlesKHR = reinterpret_cast<PFN_vkGetRayTracingShaderGroupHandlesKHR>(
        vkGetDeviceProcAddr(m_vkDevice, "vkGetRayTracingShaderGroupHandlesKHR"));
    my_vkCreateRayTracingPipelinesKHR = reinterpret_cast<PFN_vkCreateRayTracingPipelinesKHR>(
        vkGetDeviceProcAddr(m_vkDevice, "vkCreateRayTracingPipelinesKHR"));

    my_vkGetBufferDeviceAddress =
        reinterpret_cast<PFN_vkGetBufferDeviceAddress>(vkGetDeviceProcAddr(m_vkDevice, "vkGetBufferDeviceAddress"));

    m_rayTracingPipelinePropertiesKHR.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR;
    VkPhysicalDeviceProperties2 properties2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
                                            &m_rayTracingPipelinePropertiesKHR};
    my_vkGetPhysicalDeviceProperties2(physicalDevice, &properties2);

    //
    auto queueFamilyProperties = queryQueueFamilyProperties(physicalDevice);

    auto defaultQueueFamilyIndex = findQueueFamilyIndexByFlag(
        queueFamilyProperties, (VkQueueFlags)(VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT));

    auto presentQueueFamilyIndex = defaultQueueFamilyIndex;

    m_commandPool = createCommandPool(m_vkDevice, defaultQueueFamilyIndex);

    m_defaultCmdBuffer= createCommandBuffers(m_vkDevice, m_commandPool, 1)[0];

    //create default descriptor pool
    VkDescriptorPoolSize poolSizes[]{
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 100},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 100},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 100},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 100},
        {VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 100},
    };
    VkDescriptorPoolCreateInfo poolCI{
        VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, 0, {}, 300, (uint32_t)std::size(poolSizes), poolSizes};
    CHECK_VK_RESULT(vkCreateDescriptorPool(m_vkDevice, &poolCI, nullptr, &m_defaultDescriptorPool))

    // VkCommandBufferAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, m_commandPool,
    //                                          VK_COMMAND_BUFFER_LEVEL_PRIMARY, FRAMES_IN_FLIGHT};
    // CHECK_VK_RESULT(vkAllocateCommandBuffers(m_vkDevice, &allocateInfo, m_primaryCmdBuffers))

    vkGetDeviceQueue(m_vkDevice, defaultQueueFamilyIndex, 0, &m_defaultQueue);

    //
    CreateRenderPass();
    CreatePipeline();
    // add materials
    {
        //
        m_materials.emplace_back();
        auto &mat = m_materials.back();
        //
        mat.color = {1, 0, 0};
    }
    {
        //
        m_materials.emplace_back();
        auto &mat = m_materials.back();
        //
        mat.color = {1, 1, 1};
    }

    // add mesh, test triangle
    {
        m_meshes.emplace_back(std::make_unique<Mesh>());
        auto mesh = m_meshes.back().get();
        mesh->material = &m_materials[0];
        // mesh->vertices = {
        //     {{0, 0, 0}},
        //     {{1, 0, 0}},
        //     {{0, 1, 0}},
        // };
        mesh->LoadObj("sphere/sphere.obj");
        // mesh->LoadObj("chinesedragon/chinesedragon.obj");
        mesh->Upload(m_vkPhysicalDevice, m_vkDevice, m_defaultCmdBuffer, m_defaultQueue);
    }
    {
        m_meshes.emplace_back(std::make_unique<Mesh>());
        auto mesh = m_meshes.back().get();
        mesh->material = &m_materials[1];
        mesh->vertices = {
            {{-1, 0, -1}, {0, 1, 0}},
            {{-1, 0, 1}, {0, 1, 0}},
            {{1, 0, 1}, {0, 1, 0}},
            //
            {{-1, 0, -1}, {0, 1, 0}},
            {{1, 0, 1}, {0, 1, 0}},
            {{1, 0, -1}, {0, 1, 0}},
        };
        for (auto &e : mesh->vertices) {
            e.pos *= 3;
        }
        // mesh->LoadObj("sphere/sphere.obj");
        // mesh->LoadObj("chinesedragon/chinesedragon.obj");
        mesh->Upload(m_vkPhysicalDevice, m_vkDevice, m_defaultCmdBuffer, m_defaultQueue);
    }
    // {
    //     m_meshes.emplace_back(std::make_unique<Mesh>());
    //     auto mesh = m_meshes.back().get();
    //     mesh->material = &m_materials[1];
    //     mesh->vertices = {
    //         {{-1, -1, 0}, {0, 0, 1}},
    //         {{1, -1, 0}, {0, 0, 1}},
    //         {{-1, 1, 0}, {0, 0, 1}},
    //     };
    //     for (auto &e : mesh->vertices) {
    //         e.pos *= 3;
    //     }
    //     // mesh->LoadObj("sphere/sphere.obj");
    //     // mesh->LoadObj("chinesedragon/chinesedragon.obj");
    //     mesh->Upload(m_vkPhysicalDevice, m_vkDevice, m_defaultCmdBuffer, m_defaultQueue);
    // }

    CreateSamplers();

    CreateEnvImage();

    CreateTopAS();

    CreateDescriptorSet();

    // uboCamera.projInverse = glm::inverse(glm::perspective(glm::radians(60.f), float(width) / height, 0.1f, 100.f));
    // uboCamera.viewInverse = glm::inverse(glm::lookAt(glm::vec3{0, 30, 0}, {}, {0, 1, -1}));
    // uboCamera.viewInverse = glm::inverse(glm::lookAt(cameraPos, {0, 0, 0}, {0, 1, 0}));
    // uboCamera.viewInverse = glm::inverse(glm::lookAt(glm::vec3{0, 10, 0}, {0,50,0}, {0, 1, -1}));
    // uboCamera.vertexSize = sizeof(Vertex);
    // uboCamera.frame = 0;
}
void TestRayTracing::AddRenderImage(int width, int height) {
    //
    auto renderImage = m_renderImages.emplace_back(std::make_unique<RenderImage>()).get();
    renderImage->Init(m_vkPhysicalDevice, m_vkDevice, m_defaultDescriptorPool, m_descriptorSetLayout1, width, height);
}
void TestRayTracing::SetCameraPos(XrPosef const &pose, int viewIndex) {
    //
    m_renderImages[viewIndex]->SetCameraPos(pose);
}
void TestRayTracing::CreateSamplers(){
    // create default sammpler
    VkSamplerCreateInfo samplerCI{
        VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        0,
        {},
        VK_FILTER_LINEAR,
        VK_FILTER_LINEAR,
        VK_SAMPLER_MIPMAP_MODE_NEAREST,
        VK_SAMPLER_ADDRESS_MODE_REPEAT,
        VK_SAMPLER_ADDRESS_MODE_REPEAT,
        VK_SAMPLER_ADDRESS_MODE_REPEAT,
        0,
        VK_TRUE,
        5,
        VK_FALSE,
    };

    CHECK_VK_RESULT(vkCreateSampler(m_vkDevice, &samplerCI, nullptr, &m_defaultSampler));
}
void TestRayTracing::loadImageFromFile(const char *file, VkImage &image, VkImageView &imageView, VkDeviceMemory &imageMemory) {
    int width, height, components;
    stbi_set_flip_vertically_on_load(true);

    bool isHdr = stbi_is_hdr(file);

    int componnetSize = 1;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    void *pixels;
    if (isHdr) {
        componnetSize = 4;
        format = VK_FORMAT_R32G32B32A32_SFLOAT;
        pixels = stbi_loadf(file, &width, &height, &components, 4);  // force load an alpha channel,even not exist
    } else {
        componnetSize = 1;
        format = VK_FORMAT_R8G8B8A8_UNORM;
        pixels = stbi_load(file, &width, &height, &components, 4);  // force load an alpha channel,even not exist
    }
    if (!pixels) throw std::runtime_error("failed to load texture image!");
    auto mipmapLevels = static_cast<uint32_t>(std::floor(std::log2((std::max)(width, height))) + 1);

    VkDeviceSize imageSize = width * height * 4 * componnetSize;

    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;

    createBuffer(m_vkPhysicalDevice, m_vkDevice, imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, {}, stagingBuffer,
                 stagingBufferMemory);

    void *data;
    vkMapMemory(m_vkDevice, stagingBufferMemory, 0, imageSize, 0, &data);
    memcpy(data, pixels, static_cast<size_t>(imageSize));
    vkUnmapMemory(m_vkDevice, stagingBufferMemory);

    stbi_image_free(pixels);

    VkImageCreateInfo imageCreateInfo{
        VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        nullptr,
        0,  // VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT,
        VK_IMAGE_TYPE_2D,
        format,
        {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1},
        1,  // mipmapLevels,
        1,
        VK_SAMPLE_COUNT_1_BIT,
        VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        VK_SHARING_MODE_EXCLUSIVE,
        0,
        nullptr,  // ignore
        VK_IMAGE_LAYOUT_UNDEFINED};

    createImage(m_vkPhysicalDevice, m_vkDevice, imageCreateInfo, VK_MEMORY_HEAP_DEVICE_LOCAL_BIT, image, imageMemory);

    ExecuteCommand(m_defaultCmdBuffer, m_defaultQueue, [&](VkCommandBuffer cmdBuffer) {
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                                     nullptr,
                                     0,
                                     VK_ACCESS_TRANSFER_WRITE_BIT,
                                     VK_IMAGE_LAYOUT_UNDEFINED,
                                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                     VK_QUEUE_FAMILY_IGNORED,
                                     VK_QUEUE_FAMILY_IGNORED,
                                     image,
                                     {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        vkCmdPipelineBarrier(cmdBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &barrier);

        // 2. copy buffer to image
        VkBufferImageCopy region{0,  0,
                                 0,  {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                 {}, {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1}};
        vkCmdCopyBufferToImage(cmdBuffer, stagingBuffer, image, barrier.newLayout, 1, &region);

        // generateMipmaps(cmdBuffer, image, width, height, mipmapLevels, VK_FILTER_LINEAR);
        setImageLayout(cmdBuffer, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       VK_IMAGE_ASPECT_COLOR_BIT);
    });

    vkDestroyBuffer(m_vkDevice, stagingBuffer, nullptr);
    vkFreeMemory(m_vkDevice, stagingBufferMemory, nullptr);

    // create imageview
    VkImageViewCreateInfo imageViewCreateInfo{
        VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, image, VK_IMAGE_VIEW_TYPE_2D, format, {},
        {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    CHECK_VK_RESULT(vkCreateImageView(m_vkDevice, &imageViewCreateInfo, nullptr, &imageView));
}
void TestRayTracing::CreateEnvImage() {
    //
    // const char *envImageFile = "empty-modern-interior-room.jpg";
    const char *envImageFile = "unfinished_office_night_4k.hdr";
    // const char* envImageFile="testAssets/images/eqimages/interior-of-a-reception-area.jpg";

    loadImageFromFile(envImageFile, envImage, envImageView, envImageMemory);
}
void TestRayTracing::CreateRenderPass(){
    //
    VkFormat colorFmt = VK_FORMAT_R8G8B8A8_SRGB;
    VkFormat depthFmt = VK_FORMAT_D32_SFLOAT;

    VkSubpassDescription subpass = {};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;

    VkAttachmentReference colorRef = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depthRef = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

    std::array<VkAttachmentDescription, 2> at = {};

    VkRenderPassCreateInfo rpInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rpInfo.attachmentCount = 0;
    rpInfo.pAttachments = at.data();
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;

    if (colorFmt != VK_FORMAT_UNDEFINED) {
        colorRef.attachment = rpInfo.attachmentCount++;

        at[colorRef.attachment].format = colorFmt;
        at[colorRef.attachment].samples = VK_SAMPLE_COUNT_1_BIT;
        at[colorRef.attachment].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        at[colorRef.attachment].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        at[colorRef.attachment].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        at[colorRef.attachment].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at[colorRef.attachment].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        at[colorRef.attachment].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;
    }

    if (depthFmt != VK_FORMAT_UNDEFINED) {
        depthRef.attachment = rpInfo.attachmentCount++;

        at[depthRef.attachment].format = depthFmt;
        at[depthRef.attachment].samples = VK_SAMPLE_COUNT_1_BIT;
        at[depthRef.attachment].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        at[depthRef.attachment].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        at[depthRef.attachment].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        at[depthRef.attachment].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at[depthRef.attachment].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        at[depthRef.attachment].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        subpass.pDepthStencilAttachment = &depthRef;
    }

    CHECK_VK_RESULT(vkCreateRenderPass(m_vkDevice, &rpInfo, nullptr, &m_renderPass));
}
void TestRayTracing::CreatePipeline() {
    {
        // create descriptor set layout
        VkDescriptorSetLayoutBinding bindings[]{
            {0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_FRAGMENT_BIT},  // as
            {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT},              // mesh datas
            {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT},      // env image
        };
        VkDescriptorSetLayoutCreateInfo setLayoutCI{
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, 0, {}, (uint32_t)std::size(bindings), bindings};

        CHECK_VK_RESULT(vkCreateDescriptorSetLayout(m_vkDevice, &setLayoutCI, nullptr, &m_descriptorSetLayout0));
    }
    {
        // create descriptor set layout
        VkDescriptorSetLayoutBinding bindings[]{
            {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
             VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT},  // camera
        };
        VkDescriptorSetLayoutCreateInfo setLayoutCI{
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, 0, {}, (uint32_t)std::size(bindings), bindings};

        CHECK_VK_RESULT(vkCreateDescriptorSetLayout(m_vkDevice, &setLayoutCI, nullptr, &m_descriptorSetLayout1));
        CHECK_VK_RESULT(vkCreateDescriptorSetLayout(m_vkDevice, &setLayoutCI, nullptr, &m_descriptorSetLayout2));
    }

    VkDescriptorSetLayout layouts[]{m_descriptorSetLayout0, m_descriptorSetLayout1, m_descriptorSetLayout2};
    //
    VkPipelineLayoutCreateInfo pipelineLayoutCI{
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, 0, {}, std::size(layouts), layouts,
    };
    CHECK_VK_RESULT(vkCreatePipelineLayout(m_vkDevice, &pipelineLayoutCI, nullptr, &m_pipelineLayout));

#define SHADER_DIR "src/tests/hello_xr/vulkan_shaders/"

    auto vertexShaderModule = createShaderModule(m_vkDevice, readFile(SHADER_DIR "scene.vert.spv"));
    auto fragShaderModule = createShaderModule(m_vkDevice, readFile(SHADER_DIR "scene.frag.spv"));

    std::vector<VkPipelineShaderStageCreateInfo> shaderStageCreateInfos;

    VkPipelineShaderStageCreateInfo shaderStageCreateInfo{
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, 0, "main"};

    {
        shaderStageCreateInfo.stage = VK_SHADER_STAGE_VERTEX_BIT;
        shaderStageCreateInfo.module = vertexShaderModule;
        shaderStageCreateInfos.emplace_back(shaderStageCreateInfo);
    }
    {
        shaderStageCreateInfo.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        shaderStageCreateInfo.module = fragShaderModule;
        shaderStageCreateInfos.emplace_back(shaderStageCreateInfo);
    }

    VkVertexInputBindingDescription vertexInputBindingDescriptions[]{
        {0, sizeof(float) * 6, VK_VERTEX_INPUT_RATE_VERTEX},
    };
    VkVertexInputAttributeDescription vertexInputAttributeDescriptions[]{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
    };

    VkPipelineVertexInputStateCreateInfo vertexInputCI{
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        0,
        {},
        1,
        vertexInputBindingDescriptions,
        2,
        vertexInputAttributeDescriptions,
    };
    VkPipelineInputAssemblyStateCreateInfo inputAssemblyStateCreateInfo{
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        0,
        {},
        VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        VK_FALSE,
    };
    VkPipelineTessellationStateCreateInfo tessellationStateCreateInfo{
        VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO,
    };

    VkViewport viewport{};
    VkRect2D scissor{};

    VkPipelineViewportStateCreateInfo viewportStateCreateInfo{
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, 0, {}, 1, &viewport, 1, &scissor};
    VkPipelineRasterizationStateCreateInfo rasterizationStateCreateInfo{
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        0,
        {},
        VK_FALSE,
        VK_FALSE,
        VK_POLYGON_MODE_FILL,
        VK_CULL_MODE_BACK_BIT,
        VK_FRONT_FACE_COUNTER_CLOCKWISE,
        VK_FALSE,
    };
    VkPipelineMultisampleStateCreateInfo multisampleStateCreateInfo{
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        0,
        {},
        VK_SAMPLE_COUNT_1_BIT,
    };
    VkPipelineDepthStencilStateCreateInfo depthStencilStateCreateInfo{
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        0,
        {},
        VK_TRUE,
        VK_TRUE,
        VK_COMPARE_OP_LESS,
        VK_FALSE,
        VK_FALSE,
        {},
        {},
        0.f,
        1.f};

    VkPipelineColorBlendAttachmentState colorBlendAttachmentState{
        VK_FALSE,
    };
    colorBlendAttachmentState.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo colorBlendStateCreateInfo{
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, 0, {}, VK_FALSE, {}, 1, &colorBlendAttachmentState,
    };
    VkDynamicState dynamicStates[]{
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
    };

    VkPipelineDynamicStateCreateInfo dynamicStateCreateInfo{
        VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, 0, {}, 2, dynamicStates};

    VkGraphicsPipelineCreateInfo pipelineCI{
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        0,
        {},
        (uint32_t)shaderStageCreateInfos.size(),
        shaderStageCreateInfos.data(),
        &vertexInputCI,
        &inputAssemblyStateCreateInfo,
        &tessellationStateCreateInfo,
        &viewportStateCreateInfo,
        &rasterizationStateCreateInfo,
        &multisampleStateCreateInfo,
        &depthStencilStateCreateInfo,
        &colorBlendStateCreateInfo,
        &dynamicStateCreateInfo,
        m_pipelineLayout,
        m_renderPass,
        0,
    };

    pipelineCI.layout = m_pipelineLayout;

    CHECK_VK_RESULT(vkCreateGraphicsPipelines(m_vkDevice, VK_NULL_HANDLE, 1, &pipelineCI, nullptr, &m_pipeline));

    vkDestroyShaderModule(m_vkDevice, vertexShaderModule, nullptr);
    vkDestroyShaderModule(m_vkDevice, fragShaderModule, nullptr);
}

void TestRayTracing::CreateTopAS() {
    //config scene
    for (auto &mesh : m_meshes) {
        auto &meshView = scene.meshViews.emplace_back();
        meshView.mesh = mesh.get();
    }
    {
        auto &meshView = scene.meshViews[0];
        meshView.uboMeshAttribute.model = glm::translate(glm::mat4(1), {0, -1, 0});
        meshView.uboMeshAttribute.baseColor = meshView.mesh->material->color;

        createBuffer(m_vkPhysicalDevice, m_vkDevice, sizeof(UBOMeshAttribute),
                     VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                         VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, meshView.transformBuffer, meshView.transformBufferMemory,
                     &meshView.uboMeshAttribute);
    }
    {
        auto &meshView = scene.meshViews[1];
        meshView.uboMeshAttribute.model = glm::translate(glm::mat4(1), {0, -2, 0});
        meshView.uboMeshAttribute.baseColor = meshView.mesh->material->color;
    }

    std::vector<VkAccelerationStructureInstanceKHR> instances;
    std::vector<MeshData> meshDatas;
    int i = 0;

    std::vector<VkDescriptorSetLayout> setLayouts{m_descriptorSetLayout2};

    for (auto &e : scene.meshViews) {
        createBuffer(m_vkPhysicalDevice, m_vkDevice, sizeof(UBOMeshAttribute),
                     VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, e.transformBuffer, e.transformBufferMemory,
                     &e.uboMeshAttribute);
        //
        VkDescriptorBufferInfo uboBufferInfo{e.transformBuffer, 0, VK_WHOLE_SIZE};

        e.descriptorSet = createDescriptorSets(m_vkDevice, m_defaultDescriptorPool, setLayouts)[0];

        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, 0, e.descriptorSet, 0, 0, 1,
                                   VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,      0, &uboBufferInfo};

        vkUpdateDescriptorSets(m_vkDevice, 1, &write, 0, 0);

        //
        meshDatas.emplace_back(MeshData{
            .vertexBufferDeviceAddress = getBufferDeviceAddress(m_vkDevice, e.mesh->vertexBuffer),
            .color = e.mesh->material->color,
        });
        auto transform = ToTransformMatrixKHR(e.uboMeshAttribute.model);
        instances.emplace_back(transform, i, 0xff, 0, VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR,
                               e.mesh->blas.deviceAddress);
        ++i;
    };

    auto size = sizeof(VkAccelerationStructureInstanceKHR) * scene.meshViews.size();
    createBuffer(m_vkPhysicalDevice, m_vkDevice, size,
                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                     VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, scene.tlas.instancesBuffer, scene.tlas.instancesBufferMemory,
                 instances.data());

    auto size2 = sizeof(MeshData) * meshDatas.size();
    createBuffer(m_vkPhysicalDevice, m_vkDevice, size2,
                 VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, {},
                 scene.tlas.meshDataBuffer, scene.tlas.meshDataBufferMemory, meshDatas.data());

    //
    VkAccelerationStructureGeometryKHR asGeometry{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR,
                                                0,
                                                VK_GEOMETRY_TYPE_INSTANCES_KHR,
                                                {},
                                                VK_GEOMETRY_OPAQUE_BIT_KHR};
    asGeometry.geometry.instances = VkAccelerationStructureGeometryInstancesDataKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR, 0, VK_FALSE,
        getBufferDeviceAddress(m_vkDevice, scene.tlas.instancesBuffer)};

    // 1. describe AS geometries
    VkAccelerationStructureBuildGeometryInfoKHR accelerationStructureBuildGeometryInfoKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR,
        0,
        VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,
        VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR,
        VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR,
        {},
        {},
        1,
        &asGeometry};

    VkAccelerationStructureBuildSizesInfoKHR accelerationStructureBuildSizesInfoKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR,
    };

    // 2. get AS structure build size
    uint32_t maxPrimitiveCounts[]{static_cast<uint32_t>(scene.meshViews.size())};
    my_vkGetAccelerationStructureBuildSizesKHR(m_vkDevice, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                               &accelerationStructureBuildGeometryInfoKHR, maxPrimitiveCounts,
                                               &accelerationStructureBuildSizesInfoKHR);
    // 3. create AS structure, not build yet
    scene.tlas.as = createAS(m_vkPhysicalDevice, m_vkDevice, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,
                       accelerationStructureBuildSizesInfoKHR);

    // 4. create scratch buffer
    VkBuffer scratchBuffer;
    VkDeviceMemory scratchBufferMemory;
    createBuffer(m_vkPhysicalDevice, m_vkDevice, accelerationStructureBuildSizesInfoKHR.buildScratchSize,
                 VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, scratchBuffer,
                 scratchBufferMemory);

    // 4. build AS
    accelerationStructureBuildGeometryInfoKHR.dstAccelerationStructure = scene.tlas.as.handle;
    accelerationStructureBuildGeometryInfoKHR.scratchData.deviceAddress =
        getBufferDeviceAddress(m_vkDevice, scratchBuffer);

    VkAccelerationStructureBuildRangeInfoKHR accelerationStructureBuildRangeInfoKHR{
        maxPrimitiveCounts[0],
    };
    VkAccelerationStructureBuildRangeInfoKHR *accelerationStructureBuildRangeInfoKHRs[]{
        &accelerationStructureBuildRangeInfoKHR};

    ExecuteCommand(m_defaultCmdBuffer, m_defaultQueue, [&](VkCommandBuffer cmdBuffer) {
        my_vkCmdBuildAccelerationStructuresKHR(cmdBuffer, 1, &accelerationStructureBuildGeometryInfoKHR,
                                               accelerationStructureBuildRangeInfoKHRs);

    });
    VkAccelerationStructureDeviceAddressInfoKHR accelerationStructureDeviceAddressInfoKHR{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR, 0, scene.tlas.as.handle};

    //
    scene.tlas.as.deviceAddress =
        my_vkGetAccelerationStructureDeviceAddressKHR(m_vkDevice, &accelerationStructureDeviceAddressInfoKHR);

    // destroy sratch buffer
    vkDestroyBuffer(m_vkDevice, scratchBuffer, nullptr);
    vkFreeMemory(m_vkDevice, scratchBufferMemory, nullptr);
}
void TestRayTracing::CreateDescriptorSet() {
    std::vector<VkDescriptorSetLayout> setLayouts{m_descriptorSetLayout0};
    m_descriptorSet = createDescriptorSets(m_vkDevice, m_defaultDescriptorPool, setLayouts)[0];

    // write descriptor set
    VkDescriptorImageInfo envImageInfo{m_defaultSampler, envImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorBufferInfo uboMeshDataBufferInfo{scene.tlas.meshDataBuffer, 0, VK_WHOLE_SIZE};

    VkWriteDescriptorSetAccelerationStructureKHR writeDescriptorSetAccelerationStructureKHR{
        VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR,
        0,
        1,
        &scene.tlas.as.handle,
    };

    VkWriteDescriptorSet writes[]{
        {
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            &writeDescriptorSetAccelerationStructureKHR,
            m_descriptorSet,
            0,
            0,
            1,
            VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR,
        },
        {
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            0,
            m_descriptorSet,
            1,
            0,
            1,
            VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            nullptr,
            &uboMeshDataBufferInfo,
        },
        {
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            0,
            m_descriptorSet,
            2,
            0,
            1,
            VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            &envImageInfo,
        },
    };
    vkUpdateDescriptorSets(m_vkDevice, std::size(writes), writes, 0, 0);
}

void TestRayTracing::RecordCommandBuffer(VkCommandBuffer cmdBuffer, int viewIndex) {
    //
    auto handleSizeAligned = alignedSize(m_rayTracingPipelinePropertiesKHR.shaderGroupHandleSize,
                                         m_rayTracingPipelinePropertiesKHR.shaderGroupHandleAlignment);

    auto &renderImage = m_renderImages[viewIndex];

    vkCmdBindPipeline(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);

    // VkViewport viewport{0, 0, renderImage->width, renderImage->height, 0, 1};
    VkViewport viewport{0, static_cast<float>(renderImage->height), static_cast<float>(renderImage->width), static_cast<float>(renderImage->height), 0, 1};
    vkCmdSetViewport(cmdBuffer, 0, 1, &viewport);
    VkRect2D scissor{{}, {static_cast<uint32_t>(renderImage->width), static_cast<uint32_t>(renderImage->height)}};
    vkCmdSetScissor(cmdBuffer, 0, 1, &scissor);

    vkCmdBindDescriptorSets(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipelineLayout, 0, 1, &m_descriptorSet, 0, 0);
    vkCmdBindDescriptorSets(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipelineLayout, 1, 1,
                            &renderImage->descriptorSet, 0, 0);

    for (auto &e : scene.meshViews) {
        vkCmdBindDescriptorSets(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipelineLayout, 2, 1, &e.descriptorSet, 0,
                                0);
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmdBuffer, 0, 1, &e.mesh->vertexBuffer, &offset);
        vkCmdDraw(cmdBuffer, e.mesh->vertices.size(), 1, 0, 0);
    }
}