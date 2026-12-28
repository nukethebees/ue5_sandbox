cbuffer Frame : register(b0) {
    float4 camera_origin;
    float4 camera_forward;
    float4 camera_right;
    float4 camera_up;
};

RaytracingAccelerationStructure scene : register(t0);
StructuredBuffer<float4> colours : register(t1);
RWTexture2D<float4> image : register(u0);

static float3 const face_normals[6] = {float3(0, 0, -1),
                                       float3(0, 0, 1),
                                       float3(0, -1, 0),
                                       float3(0, 1, 0),
                                       float3(-1, 0, 0),
                                       float3(1, 0, 0)};

float3 trace_scene(RayDesc ray) {
    RayQuery<RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> query;
    query.TraceRayInline(scene, RAY_FLAG_NONE, 0xff, ray);
    // Only opaque triangles participate, so traversal completes in one call.
    query.Proceed();
    if (query.CommittedStatus() != COMMITTED_TRIANGLE_HIT) {
        return float3(0.006f, 0.009f, 0.02f);
    }

    float4 colour = colours[query.CommittedInstanceIndex()];
    if (colour.w != 0.0f) {
        return colour.rgb;
    }

    float3 local_normal = face_normals[query.CommittedPrimitiveIndex() / 2];
    float3x3 inverse = (float3x3)query.CommittedWorldToObject3x4();
    float3 normal = normalize(mul(transpose(inverse), local_normal));
    float3 light = normalize(float3(-0.6f, -0.4f, 0.8f));
    float diffuse = saturate(dot(normal, light));
    return colour.rgb * (0.22f + 0.78f * diffuse);
}

[RootSignature(
    "RootConstants(num32BitConstants=16, b0), SRV(t0), SRV(t1), DescriptorTable(UAV(u0))")]
    [numthreads(8, 8, 1)] void
    main(uint3 thread : SV_DispatchThreadID) {
        uint width, height;
        image.GetDimensions(width, height);
        if (thread.x >= width || thread.y >= height) {
            return;
        }

        float2 pixel = (2.0f * (float2(thread.xy) + 0.5f) - float2(width, height)) / float(width);
        float3 direction =
            camera_forward.xyz + pixel.x * camera_right.xyz - pixel.y * camera_up.xyz;
        RayDesc ray;
        ray.Origin = camera_origin.xyz;
        ray.Direction = normalize(direction);
        ray.TMin = 0.0f;
        ray.TMax = 1e30f;
        image[thread.xy] = float4(trace_scene(ray), 1.0f);
    }
