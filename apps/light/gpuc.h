// One source for two machines: the same C runs on the PS5's graphics chip (OpenCL C, gfx1013) and on a laptop (clang or
// zig cc, C11). Write a look here, see it as a picture on the laptop, and let check_chip.sh say what it costs on the chip.
// Rules for code that includes this file: only FN functions; no recursion, function pointers, doubles, globals that change,
// libm or stdio; loops with a fixed upper bound; big data comes in through GLOBAL pointers; small structs go by value.
#pragma once
#ifdef __OPENCL_C_VERSION__
#define GLOBAL __global
#define CONSTANT __constant
#define FN static inline __attribute__((always_inline))
typedef unsigned int uint;
#else
#include <math.h>
#define GLOBAL
#define CONSTANT const
#define FN static inline __attribute__((unused))
typedef unsigned int uint;
#endif
typedef float float2 __attribute__((ext_vector_type(2)));
typedef float float3 __attribute__((ext_vector_type(3)));  // 16 bytes in memory, as in OpenCL
typedef float float4 __attribute__((ext_vector_type(4)));
typedef int int2 __attribute__((ext_vector_type(2)));
typedef uint uint2 __attribute__((ext_vector_type(2)));
typedef uint uint4 __attribute__((ext_vector_type(4)));

#define PI 3.14159265358979f
FN float2 f2(float x, float y) { float2 v; v.x = x; v.y = y; return v; }
FN float3 f3(float x, float y, float z) { float3 v; v.x = x; v.y = y; v.z = z; return v; }
FN float3 f3s(float x) { return f3(x, x, x); }
FN float4 f4(float x, float y, float z, float w) { float4 v; v.x = x; v.y = y; v.z = z; v.w = w; return v; }

#ifdef __OPENCL_C_VERSION__
FN float g_floor(float x) { return __builtin_floorf(x); }
FN float g_sin(float x) { x *= 0.159154943f; return __builtin_amdgcn_sinf(x - __builtin_floorf(x)); }  // the chip counts in turns
FN float g_cos(float x) { x *= 0.159154943f; return __builtin_amdgcn_cosf(x - __builtin_floorf(x)); }
FN float g_sqrt(float x) { return __builtin_sqrtf(x); }
FN float g_rsqrt(float x) { return __builtin_amdgcn_rsqf(x); }
FN float g_exp2(float x) { return __builtin_exp2f(x); }
FN float g_log2(float x) { return __builtin_log2f(x); }
FN float g_abs(float x) { return __builtin_fabsf(x); }
FN float g_min(float a, float b) { return __builtin_fminf(a, b); }
FN float g_max(float a, float b) { return __builtin_fmaxf(a, b); }
FN uint g_bits(float x) { return __builtin_astype(x, uint); }
FN float g_float(uint x) { return __builtin_astype(x, float); }
#else
FN float g_floor(float x) { return floorf(x); }
FN float g_sin(float x) { return sinf(x); }
FN float g_cos(float x) { return cosf(x); }
FN float g_sqrt(float x) { return sqrtf(x); }
FN float g_rsqrt(float x) { return 1.0f / sqrtf(x); }
FN float g_exp2(float x) { return exp2f(x); }
FN float g_log2(float x) { return log2f(x); }
FN float g_abs(float x) { return fabsf(x); }
FN float g_min(float a, float b) { return fminf(a, b); }
FN float g_max(float a, float b) { return fmaxf(a, b); }
FN uint g_bits(float x) { union { float f; uint u; } v; v.f = x; return v.u; }
FN float g_float(uint x) { union { float f; uint u; } v; v.u = x; return v.f; }
#endif
FN float g_fract(float x) { return x - g_floor(x); }
FN float g_clamp(float x, float low, float high) { return g_min(g_max(x, low), high); }
FN float g_sat(float x) { return g_clamp(x, 0.0f, 1.0f); }
FN float g_mix(float a, float b, float t) { return a + (b - a) * t; }
FN float g_exp(float x) { return g_exp2(x * 1.44269504f); }
FN float g_pow(float x, float y) { return x <= 0.0f ? 0.0f : g_exp2(g_log2(x) * y); }
FN float g_smooth(float low, float high, float x) { x = g_sat((x - low) / (high - low)); return x * x * (3.0f - 2.0f * x); }
FN float dot2(float2 a, float2 b) { return a.x * b.x + a.y * b.y; }
FN float dot3(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
FN float length2(float2 a) { return g_sqrt(dot2(a, a)); }
FN float length3(float3 a) { return g_sqrt(dot3(a, a)); }
FN float3 normal3(float3 a) { return a * g_rsqrt(g_max(dot3(a, a), 1e-20f)); }
FN float3 cross3(float3 a, float3 b) { return f3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
FN float3 mix3(float3 a, float3 b, float t) { return a + (b - a) * t; }
FN float3 max3(float3 a, float low) { return f3(g_max(a.x, low), g_max(a.y, low), g_max(a.z, low)); }
FN float3 reflect3(float3 d, float3 n) { return d - n * (2.0f * dot3(d, n)); }
FN float luma(float3 c) { return dot3(c, f3(0.2126f, 0.7152f, 0.0722f)); }

FN uint hash1(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
FN uint hash2(uint x, uint y) { return hash1(x + 0x9e3779b9u * hash1(y)); }
FN uint hash3(uint x, uint y, uint z) { return hash1(x + 0x9e3779b9u * hash2(y, z)); }
FN float unit(uint h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }  // 0 to just under 1
// Smooth noise, 0 to 1, one feature a unit.
FN float noise2(float2 p)
{
    const float ix = g_floor(p.x), iy = g_floor(p.y), fx = p.x - ix, fy = p.y - iy;
    const uint x = (uint)(int)ix, y = (uint)(int)iy;
    const float u = fx * fx * (3.0f - 2.0f * fx), v = fy * fy * (3.0f - 2.0f * fy);
    return g_mix(g_mix(unit(hash2(x, y)), unit(hash2(x + 1u, y)), u), g_mix(unit(hash2(x, y + 1u)), unit(hash2(x + 1u, y + 1u)), u), v);
}
FN float noise3(float3 p)
{
    const float iz = g_floor(p.z), f = p.z - iz, w = f * f * (3.0f - 2.0f * f);
    const float2 shift = f2(37.0f, 17.0f);
    return g_mix(noise2(p.xy + shift * iz), noise2(p.xy + shift * (iz + 1.0f)), w);
}

typedef struct Surface { float3 color; float rough, glow, wet; } Surface;  // color 0 to 1; rough 0 mirror to 1 chalk; glow: light it gives off

// What every picture knows. The world is in metres: x east, y up, z south; the sea's rest level is y = 0.
typedef struct Frame {
    uint width, height, number, seed;
    float time;            // seconds
    float day;             // time of day, 0 to 1: 0 midnight, 0.25 sunrise, 0.5 noon, 0.75 sunset
    float storm, fog;      // 0 to 1
    float wind;            // metres a second, along +x
    float beam;            // the lighthouse's lamp: the angle in radians, below 0 when it is dark
    float exposure, unused;
    float3 sun, moon;      // directions to them, length 1
    float3 eye, right, up, forward;  // the camera; forward has length 1 / tan(half the vertical view)
} Frame;

FN float3 view_ray(Frame f, float x, float y)  // x, y in pixels, from the top left
{
    const float h = (float)f.height;
    return normal3(f.right * ((2.0f * x - (float)f.width) / h) + f.up * (1.0f - 2.0f * y / h) + f.forward);
}
