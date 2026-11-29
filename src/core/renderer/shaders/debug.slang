#include "camera.slang"

struct VSInput {
    [[vk::location(0)]] float3 position;
    [[vk::location(1)]] float3 color;
};

[[vk::binding(0, 0)]] ConstantBuffer<Camera> m_camera;

struct VertexOutput {
    float4 position : SV_Position;
    float3 color : COLOR0;
};

[shader("vertex")]
VertexOutput vertMain(VSInput input)
{
    VertexOutput output;
    output.position = mul(m_camera.viewproj, float4(input.position, 1.0));
    output.color = input.color;
    return output;
}

[shader("fragment")]
float4 fragMain(VertexOutput input) : SV_Target0
{
    return float4(input.color, 1.0);
}
