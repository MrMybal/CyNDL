// Optional Cyveyl-side pass. Not part of CyNDL's library or shader build.
// For an indirect-only DDGI atlas: exclude primary sky and emission in the
// probe integrator when these are already represented in directDiffuse.
import cyveyl.common.Bindless;
import cyveyl.common.Units;
import cyveyl.lighting.DdgiCommon;
#include "../../shaders/shared.h"
#include "../../shaders/quality.h"

struct GuideParams {
    GpuDdgiVolume volume;
    IndirectGuide* output;
    uint2 size;
    uint worldPosition, normalRoughness; // Cyveyl FrameGuides sampled indices
    float confidence;
    uint indirectOnly; // host confirms the atlas matches the training split
};
[[vk::push_constant]] ConstantBuffer<GuideParams> pc;

[shader("compute")]
[numthreads(8, 8, 1)]
void csCyveylGuide(uint3 tid : SV_DispatchThreadID) {
    if (any(tid.xy >= pc.size)) return;
    uint index = tid.y * pc.size.x + tid.x;
    pc.output[index] = (IndirectGuide)0;
    GpuDdgiVolume v = pc.volume;
    if (pc.indirectOnly != 1 || (v.flags & 3u) != 3u ||
        v.irradianceSampledIndex == 0xffffffffu || v.visibilitySampledIndex == 0xffffffffu ||
        v.samplerIndex == 0xffffffffu || pc.worldPosition == 0xffffffffu ||
        pc.normalRoughness == 0xffffffffu || any(v.gridCountsAndRays.xyz < 2u) ||
        !isfinite(pc.confidence) || pc.confidence <= 0.f || v.biasAndStrength.z <= 0.f) return;
    float4 p = gSampledTextures[NonUniformResourceIndex(pc.worldPosition)].Load(int3(tid.xy,0));
    if (p.w <= 0.f || !all(isfinite(p))) return;
    float3 n = gSampledTextures[NonUniformResourceIndex(pc.normalRoughness)].Load(int3(tid.xy,0)).xyz;
    if (!all(isfinite(n)) || dot(n,n) < 1e-6f) return;
    n = normalize(n);
    // Both positions are camera-relative, in centimetres. A view-dependent
    // offset would move the lookup point during an orbit.
    float spacing = v.originCamRelAndSpacing.w;
    if (!isfinite(spacing) || spacing < .1f * kUnitsPerMetre) return;
    v.biasAndStrength.x = clamp(v.biasAndStrength.x,0.f,.06f * spacing);
    v.biasAndStrength.y = 0.f;
    float3 coord = (p.xyz + n * v.biasAndStrength.x - v.originCamRelAndSpacing.xyz) / spacing;
    float3 edge = min(coord, float3(v.gridCountsAndRays.xyz - 1u) - coord);
    float fade = saturate(2.f * min(edge.x, min(edge.y, edge.z)));
    if (fade <= 0.f) return;
    float3 irradiance = sampleDdgiIrradiance(p.xyz,n,float3(0.f),v);
    if (!all(isfinite(irradiance))) return;
    IndirectGuide result;
    result.incident = max(irradiance,0.f) * .31830988618f;
    result.confidence = min(.65f,pc.confidence) * fade;
    pc.output[index] = result;
}
