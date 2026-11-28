#include "camera.slang"

struct VSInput {
    [[vk::location(0)]] float3 position;
    [[vk::location(1)]] float3 normal;
};

struct MeshInstance {
    float4x4 model;
    float4x4 normalmatrix;
    float4 color;
};

[[vk::binding(0, 0)]] ConstantBuffer<Camera> m_camera;
[[vk::binding(0, 1)]] StructuredBuffer<MeshInstance> instances;

struct VertexOutput {
    float4 position : SV_Position;
    float3 normal : NORMAL;
    float4 color : COLOR0;
};

[shader("vertex")]
VertexOutput vertMain(VSInput input, uint instanceID : SV_InstanceID)
{
    MeshInstance instance = instances[instanceID];
    float4 worldpos = mul(instance.model, float4(input.position, 1.0));

    VertexOutput output;
    output.position = mul(m_camera.viewproj, worldpos);
    output.normal = mul(instance.normalmatrix, float4(input.normal, 0.0)).xyz;
    output.color = instance.color;
    return output;
}

[shader("fragment")]
float4 fragMain(VertexOutput input) : SV_Target0
{
    // one fixed directional light + ambient
    const float3 tolight = normalize(float3(0.4, 1.0, 0.3));
    const float ambient = 0.25;

    float3 n = normalize(input.normal);
    float diffuse = max(dot(n, tolight), 0.0);
    float3 rgb = input.color.rgb * (ambient + (1.0 - ambient) * diffuse);
    return float4(rgb, input.color.a);
}
