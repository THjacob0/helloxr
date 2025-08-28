#version 460
#extension GL_EXT_ray_tracing : enable

struct RayPayload {
    vec3 color;
    vec3 emission;
    float t;
    vec3 normal;
    float ior;
};

layout(location = 0) rayPayloadInEXT RayPayload rayPayload;

layout(binding = 2, set = 0) uniform sampler2D tex;

#define PI 3.141592653

vec2 CubeTexCoord2EquirectangularUV(vec3 p) {
    return vec2(atan(p.x, p.z) / PI / 2. + 0.5,  // 0 1
                asin(p.y) / PI + 0.5);           // y 0 1
}

void main() {
    rayPayload.color = vec3(0);
    rayPayload.emission= textureLod(tex, CubeTexCoord2EquirectangularUV(gl_WorldRayDirectionEXT), 0.).rgb;
    rayPayload.t = -1;
    rayPayload.ior = 1;
}