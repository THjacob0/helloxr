#version 450

layout(binding = 0, set = 1) uniform CameraProperties {
    mat4 view;
    mat4 projection;
    int vertexSize;
    int frame;
};
layout(binding = 0, set = 2) uniform UBOMeshAttribute{
    mat4 model;
    vec3 baseColor;
};

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;

layout(location = 0) out vec3 vsNormal;
layout(location = 1) out vec3 vsColor;
layout(location = 2) out vec3 vsViewVec;
layout(location = 3) out vec3 vsLightVec;
layout(location = 4) out vec3 vsWorldPos;

void main() {
    vec4 pos = model * vec4(inPosition, 1);
    gl_Position = projection * view * pos;
    vsNormal = normalize(mat3(model) * inNormal);
    vsColor = baseColor;

    vsWorldPos = vec3(model * vec4(inPosition, 1.0));
    vsNormal = normalize(mat3(model) * inNormal);
    vsLightVec = normalize(vec3(0, 1, 0));
    vsViewVec = -pos.xyz;
}
