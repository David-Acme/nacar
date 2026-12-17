#include "common.slang"

struct RectInstance
{
    float4 box;
    float4 radii;
    float4 fill;
    float4 border;
    float4 clip;
    float4 clipRadii;
    float4 params;
    float4 gradient;
    uint4 gradientRange;
};

struct GradientStop
{
    float4 color;
    float4 offset;
};

#if defined(NACAR_TARGET_D3D12)
#if !defined(NACAR_STAGE_FRAGMENT)
[[vk::binding(0, 0)]] StructuredBuffer<RectInstance> vertexInstances : register(t0, space0);
[[vk::binding(0, 1)]] ConstantBuffer<View> view : register(b0, space1);
#endif
#if !defined(NACAR_STAGE_VERTEX)
[[vk::binding(0, 2)]] StructuredBuffer<RectInstance> fragmentInstances : register(t0, space2);
[[vk::binding(1, 2)]] StructuredBuffer<GradientStop> gradientStops : register(t1, space2);
#endif
#elif defined(NACAR_TARGET_METAL)
#if !defined(NACAR_STAGE_FRAGMENT)
[[vk::binding(1, 0)]] StructuredBuffer<RectInstance> vertexInstances : register(t1);
[[vk::binding(0, 1)]] ConstantBuffer<View> view : register(b0);
#endif
#if !defined(NACAR_STAGE_VERTEX)
[[vk::binding(0, 2)]] StructuredBuffer<RectInstance> fragmentInstances : register(t0);
[[vk::binding(1, 2)]] StructuredBuffer<GradientStop> gradientStops : register(t1);
#endif
#else
#if !defined(NACAR_STAGE_FRAGMENT)
[[vk::binding(0, 0)]] StructuredBuffer<RectInstance> vertexInstances;
[[vk::binding(0, 1)]] ConstantBuffer<View> view;
#endif
#if !defined(NACAR_STAGE_VERTEX)
[[vk::binding(0, 2)]] StructuredBuffer<RectInstance> fragmentInstances;
[[vk::binding(1, 2)]] StructuredBuffer<GradientStop> gradientStops;
#endif
#endif

float gradientParameter(RectInstance rect, float2 point)
{
    const float2 start = rect.gradient.xy;
    const float2 offset = point - start;
    const uint kind = rect.gradientRange.x;
    if (kind == 1u)
    {
        const float2 direction = rect.gradient.zw - start;
        return saturate(dot(offset, direction) / dot(direction, direction));
    }
    if (kind == 2u)
    {
        return saturate(length(offset) / rect.params.y);
    }
    const float turns = atan2(offset.y, offset.x) / 6.28318530717958647692 - rect.params.z;
    return turns - floor(turns);
}

float channelBetween(float from, float to, float fraction)
{
    const float level = from + (to - from) * fraction;
    return level > 0.0 ? floor(min(level, 255.0) + 0.5) : 0.0;
}

float4 mixStops(float4 from, float4 to, float fraction)
{
    const float alpha = channelBetween(from.a, to.a, fraction);
    return float4(min(channelBetween(from.r, to.r, fraction), alpha),
                  min(channelBetween(from.g, to.g, fraction), alpha),
                  min(channelBetween(from.b, to.b, fraction), alpha),
                  alpha);
}

#if !defined(NACAR_STAGE_VERTEX)
float4 gradientColour(RectInstance rect, float2 point)
{
    const uint first = rect.gradientRange.y;
    const uint count = rect.gradientRange.z;
    const float position = gradientParameter(rect, point);
    if (position <= gradientStops[first].offset.x)
    {
        return premultiplied(gradientStops[first].color);
    }
    for (uint index = 0u; index + 1u < count; index++)
    {
        const float low = gradientStops[first + index].offset.x;
        const float high = gradientStops[first + index + 1u].offset.x;
        if (position < high)
        {
            return mixStops(premultiplied(gradientStops[first + index].color),
                            premultiplied(gradientStops[first + index + 1u].color),
                            (position - low) / (high - low));
        }
    }
    return premultiplied(gradientStops[first + count - 1u].color);
}
#endif

#if !defined(NACAR_STAGE_FRAGMENT)
[shader("vertex")]
Varyings vertexMain(uint corner : NACAR_VERTEX_ID, uint instanceId : NACAR_INSTANCE_ID)
{
    const uint index = view.batch.x + instanceId;
    const RectInstance rect = vertexInstances[index];
    const float4 bounds = float4(rect.box.x - 1.0, rect.box.y - 1.0,
                                 rect.box.x + rect.box.z + 1.0, rect.box.y + rect.box.w + 1.0);
    Varyings result;
    result.position = viewportPosition(quadCorner(corner, bounds), view.viewport);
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
    const float4 clipRadii = fitRadii(rect.clip, rect.clipRadii);
    const float clipByte = levelOf(coverage(point, rect.clip, clipRadii));
    const float4 radii = fitRadii(rect.box, rect.radii);
    const float outer = coverage(point, rect.box, radii);
    const float borderWidth = rect.params.x;
    const float4 insetBox = float4(rect.box.xy + borderWidth, rect.box.zw - 2.0 * borderWidth);
    const float inner = coverage(point, insetBox, max(radii - borderWidth, 0.0));
    const float shapeByte = mul255(levelOf(outer), clipByte);
    float4 fill = premultiplied(rect.fill);
    if (rect.gradientRange.x != 0u)
    {
        fill = gradientColour(rect, point);
    }
    const float4 fillLayer = scaleBytes(fill, shapeByte);
    const float ringByte = mul255(levelOf(max(outer - inner, 0.0)), clipByte);
    const float4 borderLayer = scaleBytes(premultiplied(rect.border), ringByte);
    const float4 source = borderLayer + fillLayer * (1.0 - borderLayer.a / 255.0);
    return source / 255.0;
}
#endif
