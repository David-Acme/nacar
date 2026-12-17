struct RectInstance
{
    float4 box;
    float4 radii;
    float4 fill;
    float4 border;
    float4 clip;
    float4 clipRadii;
    float4 params;
};

struct View
{
    float4 viewport;
};

struct Varyings
{
    float4 position : SV_Position;
    nointerpolation uint index : INDEX;
};

#if defined(NACAR_TARGET_D3D12)
#define NACAR_VERTEX_ID SV_VertexID
#define NACAR_INSTANCE_ID SV_InstanceID
#if !defined(NACAR_STAGE_FRAGMENT)
[[vk::binding(0, 0)]] StructuredBuffer<RectInstance> vertexInstances : register(t0, space0);
[[vk::binding(0, 1)]] ConstantBuffer<View> view : register(b0, space1);
#endif
#if !defined(NACAR_STAGE_VERTEX)
[[vk::binding(0, 2)]] StructuredBuffer<RectInstance> fragmentInstances : register(t0, space2);
#endif
#elif defined(NACAR_TARGET_METAL)
#define NACAR_VERTEX_ID SV_VertexID
#define NACAR_INSTANCE_ID SV_InstanceID
#if !defined(NACAR_STAGE_FRAGMENT)
[[vk::binding(1, 0)]] StructuredBuffer<RectInstance> vertexInstances : register(t1);
[[vk::binding(0, 1)]] ConstantBuffer<View> view : register(b0);
#endif
#if !defined(NACAR_STAGE_VERTEX)
[[vk::binding(0, 2)]] StructuredBuffer<RectInstance> fragmentInstances : register(t0);
#endif
#else
#define NACAR_VERTEX_ID SV_VulkanVertexID
#define NACAR_INSTANCE_ID SV_VulkanInstanceID
[[vk::binding(0, 0)]] StructuredBuffer<RectInstance> vertexInstances;
[[vk::binding(0, 1)]] ConstantBuffer<View> view;
[[vk::binding(0, 2)]] StructuredBuffer<RectInstance> fragmentInstances;
#endif

float ratio(float length, float sum)
{
    return sum > 0.0 ? length / sum : 3.0e38;
}

float4 fitRadii(float4 box, float4 radii)
{
    const float fraction = min(min(ratio(box.z, radii.x + radii.y), ratio(box.z, radii.w + radii.z)),
                               min(ratio(box.w, radii.x + radii.w), ratio(box.w, radii.y + radii.z)));
    return fraction >= 1.0 ? radii : radii * fraction;
}

float cornerDistance(float distance, float2 offset, float2 halfSize, float2 direction, float radius)
{
    const float2 delta = direction * offset - (halfSize - radius);
    if (radius > 0.0 && delta.x > 0.0 && delta.y > 0.0)
    {
        return max(distance, length(delta) - radius);
    }
    return distance;
}

float coverage(float2 point, float4 box, float4 radii)
{
    if (box.z <= 0.0 || box.w <= 0.0)
    {
        return 0.0;
    }
    const float2 halfSize = 0.5 * box.zw;
    const float2 offset = point - (box.xy + halfSize);
    const float2 boxSide = abs(offset) - halfSize;
    const float2 outside = max(boxSide, 0.0);
    float distance = length(outside) + min(max(boxSide.x, boxSide.y), 0.0);
    distance = cornerDistance(distance, offset, halfSize, float2(-1.0, -1.0), radii.x);
    distance = cornerDistance(distance, offset, halfSize, float2(1.0, -1.0), radii.y);
    distance = cornerDistance(distance, offset, halfSize, float2(1.0, 1.0), radii.z);
    distance = cornerDistance(distance, offset, halfSize, float2(-1.0, 1.0), radii.w);
    return saturate(0.5 - distance);
}

#if !defined(NACAR_STAGE_FRAGMENT)
[shader("vertex")]
Varyings vertexMain(uint corner : NACAR_VERTEX_ID, uint index : NACAR_INSTANCE_ID)
{
    const RectInstance rect = vertexInstances[index];
    const bool right = corner == 1 || corner == 3 || corner == 4;
    const bool bottom = corner == 2 || corner == 4 || corner == 5;
    const float2 pixel = float2(right ? rect.box.x + rect.box.z + 1.0 : rect.box.x - 1.0,
                                bottom ? rect.box.y + rect.box.w + 1.0 : rect.box.y - 1.0);
    Varyings result;
    result.position = float4(pixel.x / view.viewport.x * 2.0 - 1.0, 1.0 - pixel.y / view.viewport.y * 2.0, 0.0, 1.0);
    result.index = index;
    return result;
}
#endif

#if !defined(NACAR_STAGE_VERTEX)
[shader("fragment")]
float4 fragmentMain(Varyings input) : SV_Target0
{
    const RectInstance rect = fragmentInstances[input.index];
    const float2 point = input.position.xy;
    const float4 radii = fitRadii(rect.box, rect.radii);
    const float clipCoverage = coverage(point, rect.clip, fitRadii(rect.clip, rect.clipRadii));
    const float outer = coverage(point, rect.box, radii);
    const float borderWidth = rect.params.x;
    const float4 insetBox = float4(rect.box.xy + borderWidth, rect.box.zw - 2.0 * borderWidth);
    const float inner = coverage(point, insetBox, max(radii - borderWidth, 0.0));
    const float ring = max(outer - inner, 0.0);
    const float4 fillLayer = float4(rect.fill.rgb * rect.fill.a, rect.fill.a) * (outer * clipCoverage);
    const float4 borderLayer = float4(rect.border.rgb * rect.border.a, rect.border.a) * (ring * clipCoverage);
    return borderLayer + fillLayer * (1.0 - borderLayer.a);
}
#endif
