#include "common.slang"

struct ShadowInstance
{
    float4 box;
    float4 radius;
    float4 color;
    float4 clip;
    float4 clipRadii;
    float4 params;
    float4 reach;
};

#if defined(NACAR_TARGET_D3D12)
#if !defined(NACAR_STAGE_FRAGMENT)
[[vk::binding(0, 0)]] StructuredBuffer<ShadowInstance> vertexShadows : register(t0, space0);
[[vk::binding(0, 1)]] ConstantBuffer<View> view : register(b0, space1);
#endif
#if !defined(NACAR_STAGE_VERTEX)
[[vk::binding(0, 2)]] StructuredBuffer<ShadowInstance> fragmentShadows : register(t0, space2);
#endif
#elif defined(NACAR_TARGET_METAL)
#if !defined(NACAR_STAGE_FRAGMENT)
[[vk::binding(1, 0)]] StructuredBuffer<ShadowInstance> vertexShadows : register(t1);
[[vk::binding(0, 1)]] ConstantBuffer<View> view : register(b0);
#endif
#if !defined(NACAR_STAGE_VERTEX)
[[vk::binding(0, 2)]] StructuredBuffer<ShadowInstance> fragmentShadows : register(t0);
#endif
#else
#if !defined(NACAR_STAGE_FRAGMENT)
[[vk::binding(0, 0)]] StructuredBuffer<ShadowInstance> vertexShadows;
[[vk::binding(0, 1)]] ConstantBuffer<View> view;
#endif
#if !defined(NACAR_STAGE_VERTEX)
[[vk::binding(0, 2)]] StructuredBuffer<ShadowInstance> fragmentShadows;
#endif
#endif

float curvedAt(float halfWidth, float corner, float delta)
{
    return halfWidth - corner + sqrt(max(0.0, corner * corner - delta * delta));
}

float integralAt(float x, float curved, float scale)
{
    return 0.5 * (erfApproximation((x + curved) * scale) - erfApproximation((x - curved) * scale));
}

float shadowCoverage(float2 point, ShadowInstance shadow)
{
    const float spread = shadow.params.y;
    const float halfWidth = shadow.box.z * 0.5 + spread;
    const float halfHeight = shadow.box.w * 0.5 + spread;
    if (halfWidth <= 0.0 || halfHeight <= 0.0)
    {
        return 0.0;
    }
    const float centerX = shadow.box.x + shadow.box.z * 0.5 + shadow.params.z;
    const float centerY = shadow.box.y + shadow.box.w * 0.5 + shadow.params.w;
    const float sigma = max(shadow.params.x * 0.5, 0.001);
    const float corner = clamp(shadow.radius.x + spread, 0.0, min(halfWidth, halfHeight));
    const float scale = sqrt(0.5) / sigma;
    const float straightCurved = curvedAt(halfWidth, corner, 0.0);
    const float y = point.y - centerY;
    const float low = y - halfHeight;
    const float high = y + halfHeight;
    const float start = min(max(-3.0 * sigma, low), high);
    const float end = min(max(3.0 * sigma, low), high);
    const float step = (end - start) / 4.0;
    if (step == 0.0)
    {
        return 0.0;
    }
    const float x = point.x - centerX;
    float sample = start + step * 0.5;
    float value = 0.0;
    for (int index = 0; index < 4; index++)
    {
        const float delta = min(halfHeight - corner - abs(y - sample), 0.0);
        const float curved = delta == 0.0 ? straightCurved : curvedAt(halfWidth, corner, delta);
        value += integralAt(x, curved, scale) * gaussianWeight(sample, sigma) * step;
        sample += step;
    }
    return saturate(value);
}

#if !defined(NACAR_STAGE_FRAGMENT)
[shader("vertex")]
Varyings vertexMain(uint corner : NACAR_VERTEX_ID, uint instanceId : NACAR_INSTANCE_ID)
{
    const uint index = view.batch.x + instanceId;
    const ShadowInstance shadow = vertexShadows[index];
    Varyings result;
    result.position = viewportPosition(quadCorner(corner, shadow.reach), view.viewport);
    result.index = index;
    return result;
}
#endif

#if !defined(NACAR_STAGE_VERTEX)
[shader("fragment")]
float4 fragmentMain(Varyings input) : SV_Target0
{
    const ShadowInstance shadow = fragmentShadows[input.index];
    const float2 point = input.position.xy;
    const float clipByte = levelOf(coverage(point, shadow.clip, fitRadii(shadow.clip, shadow.clipRadii)));
    const float shadowByte = levelOf(shadowCoverage(point, shadow));
    const float coverageByte = mul255(shadowByte, clipByte);
    return scaleBytes(premultiplied(shadow.color), coverageByte) / 255.0;
}
#endif
