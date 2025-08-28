#version 460

#extension GL_EXT_ray_query : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require

layout (binding = 0, set = 0) uniform accelerationStructureEXT topLevelAS;

struct MeshData {
    uint64_t vertexBufferDeviceAddress;
    vec3 color;
    float metallic;
    float roughness;
};
layout(binding = 1, set = 0) buffer MeshDatas { MeshData meshDatas[]; };

layout(binding = 2, set = 0) uniform sampler2D tex;

layout(binding = 0, set = 2) uniform UBOMeshAttribute{
    mat4 model;
    vec3 baseColor;
};

layout(buffer_reference, scalar) buffer Vertices { float v[]; };

layout(location = 0) in vec3 inNormal;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec3 inViewVec;
layout(location = 3) in vec3 inLightVec;
layout(location = 4) in vec3 inWorldPos;

layout(location = 0) out vec4 FragColor;

void main() { 
    //

    vec3 L = inLightVec;
    float NdotL = dot(L, inNormal);

    FragColor = vec4(baseColor * NdotL, 1);

    rayQueryEXT rayQuery;
	rayQueryInitializeEXT(rayQuery, topLevelAS, gl_RayFlagsTerminateOnFirstHitEXT, 0xFF, inWorldPos, 0.01, L, 1000.0);

	// Traverse the acceleration structure and store information about the first intersection (if any)
	rayQueryProceedEXT(rayQuery);

	// If the intersection has hit a triangle, the fragment is shadowed
	if (rayQueryGetIntersectionTypeEXT(rayQuery, true) == gl_RayQueryCommittedIntersectionTriangleEXT ) {
		FragColor*= 0.1;
	}
}
