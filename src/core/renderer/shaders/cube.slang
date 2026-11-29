#include "camera.slang"

struct VSInput {
    [[vk::location(0)]] float3 position;
    [[vk::location(1)]] float3 normal;
};

struct MeshInstance {
    float4x4 model;
    float4x4 normalmatrix;
    float4 color;
    float4 params; // x = emissive
};

[[vk::binding(0, 0)]] ConstantBuffer<Camera> m_camera;
[[vk::binding(0, 1)]] StructuredBuffer<MeshInstance> instances;

struct VertexOutput {
    float4 position : SV_Position;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float emissive : EMISSIVE;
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
    output.emissive = instance.params.x;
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
    float lighting = lerp(ambient + (1.0 - ambient) * diffuse, 1.0, saturate(input.emissive));
    float3 rgb = input.color.rgb * lighting;
    return float4(rgb, input.color.a);
}
