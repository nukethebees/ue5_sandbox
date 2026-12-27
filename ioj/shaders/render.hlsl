// Binary traversal adapted from TinyBVH (MIT, Jacco Bikker).
// See ../third_party/tinybvh/LICENSE.
#include "traversal.h"

ByteAddressBuffer tlas_nodes : register(t0, space0);
ByteAddressBuffer primitive_indices : register(t1, space0);
ByteAddressBuffer instances : register(t2, space0);
ByteAddressBuffer cube_nodes : register(t3, space0);
ByteAddressBuffer triangles : register(t4, space0);
RWTexture2D<float4> image : register(u0, space1);

cbuffer Frame : register(b0, space2) {
    float3 camera_origin;
    uint instance_count;
    float4 camera_forward;
    float4 camera_right;
    float4 camera_up;
};

struct Ray {
    float3 origin;
    float3 direction;
    float3 inverse;
};

static float const far_distance = 1e30f;
static float3 const background = float3(0.006f, 0.009f, 0.02f);

// Each lane starts its cube walk above its pending TLAS siblings. One extra
// entry holds the current node when both children intersect.
groupshared uint stack[IOJ_TLAS_DEPTH + IOJ_CUBE_DEPTH + 1][64];

float reciprocal(float direction) {
    return direction == 0.0f ? 0.0f : rcp(direction);
}

Ray make_ray(float3 origin, float3 direction) {
    Ray ray;
    ray.origin = origin;
    ray.direction = direction;
    ray.inverse = float3(reciprocal(direction.x), reciprocal(direction.y), reciprocal(direction.z));
    return ray;
}

float2 slab(float origin, float inverse, float lower, float upper) {
    if (inverse == 0.0f) {
        return lower <= origin && origin <= upper ? float2(0.0f, far_distance)
                                                  : float2(far_distance, -1.0f);
    }
    float a = (lower - origin) * inverse;
    float b = (upper - origin) * inverse;
    return float2(min(a, b), max(a, b));
}

float box_distance(Ray ray, float3 lower, float3 upper, float closest) {
    float2 x = slab(ray.origin.x, ray.inverse.x, lower.x, upper.x);
    float2 y = slab(ray.origin.y, ray.inverse.y, lower.y, upper.y);
    float2 z = slab(ray.origin.z, ray.inverse.z, lower.z, upper.z);
    float first = max(max(x.x, y.x), max(z.x, 0.0f));
    float last = min(min(x.y, y.y), min(z.y, closest));
    return first <= last ? first : far_distance;
}

// Both trees use TinyBVH's 64-byte BVH_GPU nodes. Leaf references encode
// the count in bits 24..30 and the first primitive offset in bits 0..23.
uint next_leaf(
    ByteAddressBuffer nodes, Ray ray, float closest, uint lane, uint bottom, inout uint top) {
    while (top > bottom) {
        uint node = stack[--top][lane];
        if ((node & 0x80000000u) != 0) {
            return node;
        }

        uint address = node * 64;
        uint4 lower = nodes.Load4(address);
        uint4 upper = nodes.Load4(address + 16);
        float left = box_distance(ray, asfloat(lower.xyz), asfloat(upper.xyz), closest);
        float right = box_distance(
            ray, asfloat(nodes.Load3(address + 32)), asfloat(nodes.Load3(address + 48)), closest);
        bool left_first = left <= right;
        if (max(left, right) < far_distance) {
            stack[top++][lane] = left_first ? upper.w : lower.w;
        }
        if (min(left, right) < far_distance) {
            stack[top++][lane] = left_first ? lower.w : upper.w;
        }
    }
    return 0;
}

void trace_cube(Ray ray, uint lane, uint bottom, inout float closest, out float3 normal) {
    normal = 0.0f;
    uint top = bottom;
    stack[top++][lane] = 0;
    while (top > bottom) {
        uint leaf = next_leaf(cube_nodes, ray, closest, lane, bottom, top);
        uint count = (leaf >> 24) & 127u;
        uint first = leaf & 0xffffffu;
        for (uint i = 0; i < count; ++i) {
            uint address = (first + i) * 48;
            float3 vertex = asfloat(triangles.Load3(address));
            float3 edge1 = asfloat(triangles.Load3(address + 16));
            float3 edge2 = asfloat(triangles.Load3(address + 32));
            float3 h = cross(ray.direction, edge2);
            float determinant = dot(edge1, h);
            if (determinant == 0.0f) {
                continue;
            }

            float inverse = rcp(determinant);
            float3 offset = ray.origin - vertex;
            float3 q = cross(offset, edge1);
            float u = dot(offset, h) * inverse;
            float v = dot(ray.direction, q) * inverse;
            float distance = dot(edge2, q) * inverse;
            if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f && distance > 0.0f && distance < closest) {
                closest = distance;
                normal = cross(edge1, edge2);
            }
        }
    }
}

float3 trace_scene(Ray ray, uint lane) {
    float closest = far_distance;
    float3 normal = 0.0f;
    float4 colour = 0.0f;
    uint top = 0;
    stack[top++][lane] = 0;
    while (top > 0) {
        uint leaf = next_leaf(tlas_nodes, ray, closest, lane, 0, top);
        uint count = (leaf >> 24) & 127u;
        uint first = leaf & 0xffffffu;
        for (uint i = 0; i < count; ++i) {
            uint instance = primitive_indices.Load((first + i) * 4);
            uint address = instance * 64;
            float4 x = asfloat(instances.Load4(address));
            float4 y = asfloat(instances.Load4(address + 16));
            float4 z = asfloat(instances.Load4(address + 32));
            float4 origin = float4(ray.origin, 1.0f);
            float3 local_origin = float3(dot(x, origin), dot(y, origin), dot(z, origin));
            // Preserve the world ray parameter through non-uniform scaling.
            float3x3 inverse = float3x3(x.xyz, y.xyz, z.xyz);
            Ray local_ray = make_ray(local_origin, mul(inverse, ray.direction));
            float previous = closest;
            float3 local_normal;
            trace_cube(local_ray, lane, top, closest, local_normal);
            if (closest < previous) {
                normal = mul(transpose(inverse), local_normal);
                colour = asfloat(instances.Load4(address + 48));
            }
        }
    }

    if (closest == far_distance) {
        return background;
    }
    if (colour.w != 0.0f) {
        return colour.rgb;
    }

    float3 light = normalize(float3(-0.6f, -0.4f, 0.8f));
    float diffuse = saturate(dot(normalize(normal), light));
    return colour.rgb * (0.22f + 0.78f * diffuse);
}

[numthreads(8, 8, 1)] void main(uint3 thread : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    uint width, height;
    image.GetDimensions(width, height);
    if (thread.x >= width || thread.y >= height) {
        return;
    }

    float3 colour = background;
    if (instance_count != 0) {
        float2 pixel = (2.0f * (float2(thread.xy) + 0.5f) - float2(width, height)) / float(width);
        float3 direction =
            camera_forward.xyz + pixel.x * camera_right.xyz - pixel.y * camera_up.xyz;
        colour = trace_scene(make_ray(camera_origin, normalize(direction)), lane);
    }
    image[thread.xy] = float4(colour, 1.0f);
}
