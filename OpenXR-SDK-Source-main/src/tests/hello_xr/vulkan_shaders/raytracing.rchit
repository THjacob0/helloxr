#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require

hitAttributeEXT vec2 attribs;

layout(binding = 0, set = 1) uniform CameraProperties 
{
	mat4 viewInverse;
	mat4 projInverse;
    int vertexSize;
} cam;

struct MeshData{
	uint64_t vertexBufferDeviceAddress;
    vec3 color;
    float metallic;
    float roughness;
};
layout(binding = 1, set = 0) buffer MeshDatas{ 
   MeshData meshDatas[];
};

struct RayPayload {
	vec3 color;
    vec3 emission;
	float t;
	vec3 normal;
	float ior;
};

layout(location = 0) rayPayloadInEXT RayPayload rayPayload;

struct Vertex {
    vec3 pos;
    vec3 normal;
};

layout(buffer_reference, scalar) buffer Vertices {float v[]; };

Vertex unpack(uint index) {
    Vertices vertices = Vertices(meshDatas[gl_InstanceID].vertexBufferDeviceAddress);

    // Unpack the vertices from the SSBO using the glTF vertex structure
    // The multiplier is the size of the vertex divided by four float components (=16 bytes)
    // const int
    const int m = cam.vertexSize / 4;

    float a0 = vertices.v[m * index + 0];
    float a1 = vertices.v[m * index + 1];
    float a2 = vertices.v[m * index + 2];
    float a3 = vertices.v[m * index + 3];
    float a4 = vertices.v[m * index + 4];
    float a5 = vertices.v[m * index + 5];

    Vertex v;
    v.pos = vec3(a0, a1, a2);
    v.normal = vec3(a3, a4, a5);
    return v;
}

void main()
{
  ivec3 index = ivec3(3 * gl_PrimitiveID, 3 * gl_PrimitiveID + 1, 3 * gl_PrimitiveID + 2);

  Vertex v0 = unpack(index.x);
  Vertex v1 = unpack(index.y);
  Vertex v2 = unpack(index.z);

  MeshData meshData=meshDatas[gl_InstanceID];

  //rayPayload.color = v0.color;
  const vec3 barycentricCoords = vec3(1.0f - attribs.x - attribs.y, attribs.x, attribs.y);
  vec3 normal = normalize(v0.normal * barycentricCoords.x + v1.normal * barycentricCoords.y + v2.normal * barycentricCoords.z);

  rayPayload.t = gl_RayTmaxEXT;
  rayPayload.normal = normal;
  rayPayload.color = meshData.color;
  rayPayload.emission = vec3(0);

  //rayPayload.ior=v0.ior;

  // Objects with full white vertex color are treated as reflectors
  //rayPayload.atten= ((v0.color.r == 1.0f) && (v0.color.g == 1.0f) && (v0.color.b == 1.0f)) ? 1.0f : 0.0f; 
}