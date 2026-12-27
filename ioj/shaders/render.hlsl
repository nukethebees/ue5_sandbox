RWTexture2D<float4> image : register(u0, space1);

[numthreads(8, 8, 1)]
void main(uint3 thread : SV_DispatchThreadID)
{
    uint width, height;
    image.GetDimensions(width, height);
    if (thread.x >= width || thread.y >= height)
    {
        return;
    }

    float2 uv = (float2(thread.xy) + 0.5f) / float2(width, height);
    image[thread.xy] = float4(uv, 0.25f, 1.0f);
}
