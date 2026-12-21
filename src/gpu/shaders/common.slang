#if defined(NACAR_TARGET_D3D12)
#define NACAR_VERTEX_ID SV_VertexID
#define NACAR_INSTANCE_ID SV_InstanceID
#elif defined(NACAR_TARGET_METAL)
#define NACAR_VERTEX_ID SV_VertexID
#define NACAR_INSTANCE_ID SV_InstanceID
#else
#define NACAR_VERTEX_ID SV_VulkanVertexID
#define NACAR_INSTANCE_ID SV_VulkanInstanceID
#endif

struct View
{
    float4 viewport;
    uint4 batch;
};

struct Varyings
{
    float4 position : SV_Position;
    nointerpolation uint index : INDEX;
};

float mul255(float first, float second)
{
    return floor((first * second + 127.5) / 255.0);
}

float levelOf(float unit)
{
    return floor(saturate(unit) * 255.0 + 0.5);
}

float4 premultiplied(float4 straight)
{
    const float alpha = levelOf(straight.a);
    return float4(mul255(levelOf(straight.r), alpha),
                  mul255(levelOf(straight.g), alpha),
                  mul255(levelOf(straight.b), alpha),
                  alpha);
}

float4 scaleBytes(float4 premultipliedBytes, float coverageByte)
{
    return float4(mul255(premultipliedBytes.r, coverageByte),
                  mul255(premultipliedBytes.g, coverageByte),
                  mul255(premultipliedBytes.b, coverageByte),
                  mul255(premultipliedBytes.a, coverageByte));
}

float2 quadCorner(uint corner, float4 leftTopRightBottom)
{
    const bool right = corner == 1 || corner == 3 || corner == 4;
    const bool bottom = corner == 2 || corner == 4 || corner == 5;
    return float2(right ? leftTopRightBottom.z : leftTopRightBottom.x,
                  bottom ? leftTopRightBottom.w : leftTopRightBottom.y);
}

float4 viewportPosition(float2 pixel, float4 viewport)
{
    return float4(pixel.x / viewport.x * 2.0 - 1.0, 1.0 - pixel.y / viewport.y * 2.0, 0.0, 1.0);
}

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

float expNegative(float t)
{
    if (t > 60.0)
    {
        return 0.0;
    }
    const float u = t / 1024.0;
    float series = 1.0 / 720.0;
    series = -1.0 / 120.0 + u * series;
    series = 1.0 / 24.0 + u * series;
    series = -1.0 / 6.0 + u * series;
    series = 0.5 + u * series;
    series = -1.0 + u * series;
    series = 1.0 + u * series;
    for (int squaring = 0; squaring < 10; squaring++)
    {
        series = series * series;
    }
    return series;
}

float erfApproximation(float x)
{
    const float magnitude = abs(x);
    const float t = 1.0 / (1.0 + 0.5 * magnitude);
    const float polynomial = 1.00002368 +
        t * (0.37409196 +
        t * (0.09678418 +
        t * (-0.18628806 +
        t * (0.27886807 +
        t * (-1.13520398 +
        t * (1.48851587 +
        t * (-0.82215223 + t * 0.17087277)))))));
    const float exponent = magnitude * magnitude + 1.26551223 - t * polynomial;
    const float complementary = exponent > 60.0 ? 0.0 : t * expNegative(exponent);
    return x < 0.0 ? complementary - 1.0 : 1.0 - complementary;
}

float gaussianWeight(float x, float sigma)
{
    return expNegative(x * x / (2.0 * sigma * sigma)) / (2.50662827463100050242 * sigma);
}
