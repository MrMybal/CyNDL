// SPDX-License-Identifier: MIT
// Passes between Cyveyl and CyNDL. Cyveyl's modules give the visibility buffer,
// the materials, the lights and the rays, CyNDL's headers give its layouts.
// Cyveyl works relative to the camera in centimetres, CyNDL from a fixed origin
// in metres.
import cyveyl.common.Bindless;
import cyveyl.common.Camera;
import cyveyl.common.Sampling;
import cyveyl.common.Units;
import cyveyl.common.Lights;
import cyveyl.material.SlabInterface;
import cyveyl.material.OpenPbrBsdf;
import cyveyl.material.MaterialSampling;
import cyveyl.atmosphere.SkyAndMultiScale;
import cyveyl.pathtracing.RayQueryCommon;
#include "cyveyl/material/MaterialEval.slang"
#include "../../shaders/shared.h"
#include "../../shaders/quality.h"

// As FrameParams in CyndlLighting.cpp.
struct FrameParams {
    GpuCameraData* camera;
    GpuMeshHeader* meshes;
    GpuInstanceData* instances;
    GpuVisibleCluster* clusters;
    GpuMaterial* materials;
    GpuLight* lights;
    GpuSkyParams* sky;
    GpuRtMeshData* rtMeshes;
    GpuRtInstanceData* rtInstances;
    QualitySurface* surfaces;
    uint* picks;
    QualitySample* samples;
    float3* direct;
    Pixel* image;
    float4* reference;
    float3* displacement;
    float3 eye;     // camera position in metres from the fixed origin
    float3 advance; // of the camera since the last frame
    uint width, height;
    uint visibility, tlas, hdr;
    uint lightCount, sampleCount, bounces, frame;
    uint skyFlags; // bit 0 multi-scale atmosphere, bit 1 clouds
    float cloudCoverage;
    uint referenceStart, referenceCount;
    float maxIndirect;
};
struct Push {
    FrameParams* params;
};
[[vk::push_constant]] ConstantBuffer<Push> pc;

QualitySurface emptySurface() {
    QualitySurface a = {};
    a.g.normal = a.g.view = kWorldUp;
    a.g.roughness = 1.f;
    return a;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void csCyndlSurface(uint3 tid : SV_DispatchThreadID) {
    FrameParams p = pc.params[0];
    if (tid.x >= p.width || tid.y >= p.height) return;
    uint i = tid.y * p.width + tid.x;
    uint raw = gSampledTexturesUint[NonUniformResourceIndex(p.visibility)].Load(int3(tid.xy, 0));
    if (raw == 0u) {
        p.surfaces[i] = emptySurface();
        p.displacement[i] = float3(0.f);
        return;
    }
    GpuCameraData cam = p.camera[0];
    float2 uv = (float2(tid.xy) + .5f) * cam.viewportAndInv.zw;
    SurfaceHit hit = decodeVisibilitySurface(raw, uv, cam, p.meshes, p.instances, p.clusters);
    float3 v = normalize(-hit.posCamRel);
    if (dot(hit.normal, v) < 0.f) flipShadingFrame(hit.normal, hit.tangent, hit.bitangent);
    ResolvedSurfaceMaterial rm = resolveMaterialTexturesForViewGrad(
        p.materials[hit.materialIndex], hit.uv, hit.uvDx, hit.uvDy, hit.normal, hit.tangent, hit.bitangent, 0.f, v);
    GpuMaterial m = rm.mat;
    OpenPbrSlab bsdf;
    bsdf.mat = m;

    float3 base = saturate(m.baseColorWeight.rgb * m.baseColorWeight.w);
    float metallic = saturate(m.baseParams.x), through = saturate(m.diffuseAndSubsurface.y);
    float ior = max(m.baseParams.z, 1.0001f), coat = saturate(m.thinFilmParams.z);
    float r = (ior - 1.f) / (ior + 1.f), c = (m.coatColorIor.w - 1.f) / (m.coatColorIor.w + 1.f);

    QualitySurface a;
    a.g.position = p.eye + hit.posCamRel * kMetresPerUnit;
    a.g.depth = max(mulMat4(cam.viewProjNoJitter, float4(hit.posCamRel, 1.f)).w * kMetresPerUnit, 1e-5f);
    a.g.normal = normalize(rm.normal);
    a.g.roughness = saturate(m.baseParams.y);
    a.g.view = v;
    a.g.metallic = metallic;
    a.g.albedo = base;
    a.g.emissive = max(bsdf.emission(), 0.f);
    // Only used to divide the traced light, then multiply the prediction. The
    // specular lobe also learns what these three leave out, as fuzz.
    a.kd = base * (1.f - metallic) * (1.f - through);
    a.f0 = saturate(lerp(rgb(r * r * saturate(m.specularColorWeight.w)), base, metallic) + rgb(coat * c * c));
    a.kt = rgb((1.f - metallic) * through);
    a.ior = ior;
    a.transmission = through;
    a.coat = coat;
    a.subsurface = saturate(m.diffuseAndSubsurface.z);
    a.material = hit.materialIndex;
    a.instance = hit.instanceIndex;
    float2 motion = computeMotionVector(hit.posCamRel, hit.prevPosCamRel, cam);
    a.motionX = motion.x;
    a.motionY = motion.y;
    p.surfaces[i] = a;
    // Each position is relative to the camera of its own frame.
    p.displacement[i] = (hit.posCamRel - hit.prevPosCamRel) * kMetresPerUnit + p.advance;
}

// As the transparency passes of Cyveyl choose their surfaces.
bool seeThrough(GpuMaterial m) {
    return m.diffuseAndSubsurface.y > .01f || (m.surfaceFlags & 4u) != 0u;
}

// The visible surface of a pixel. What Cyveyl draws over it later is skipped.
RtSurfaceHit traceVisible(FrameParams p, uint2 pixel, float3 dir) {
    bool opaque = !seeThrough(p.materials[p.surfaces[pixel.y * p.width + pixel.x].material]);
    float from = 1e-4f * kUnitsPerMetre;
    RtSurfaceHit hit;
    for (uint layer = 0; layer < 16; ++layer) {
        hit = traceClosestHit(p.tlas, 0.f, dir, from, 1e6f * kUnitsPerMetre, p.rtMeshes, p.rtInstances, p.materials);
        if (!opaque || !hit.hit || !seeThrough(p.materials[hit.materialIndex])) break;
        from = hit.t * (1.f + 1e-5f) + 1e-4f * kUnitsPerMetre;
    }
    return hit;
}

struct Traced {
    bool hit;
    float3 emission;
    Radiance light; // leaving the visible surface, without its emission
    float3 direct;  // part of light.diffuse that came straight from a light, the sky or an emitter
};

// The estimator of Cyveyl's reference (OfflinePathTracer.slang), through the
// centre of the pixel, with the light split by the lobe of the visible surface.
Traced trace(FrameParams p, uint2 pixel, inout RngState rng) {
    Traced r = {};
    GpuCameraData cam = p.camera[0];
    GpuSkyParams sky = p.sky[0];
    float2 uv = (float2(pixel) + .5f) * cam.viewportAndInv.zw;
    float3 origin = 0.f, dir = normalize(reconstructCameraRelativePos(uv, .0001f, cam));
    Radiance first = {};
    float3 throughput = 1.f, arriving = 0.f, straight = 0.f, sigma = 0.f, lastPos = 0.f;
    bool inMedium = false, lastDelta = true;
    float lastPdf = 0.f, lastTotal = -1.f;
    bool hasSun = lightsIncludeSun(p.lights, p.lightCount);

    for (uint bounce = 0; bounce < p.bounces; ++bounce) {
        RtSurfaceHit hit;
        if (bounce == 0)
            hit = traceVisible(p, pixel, dir);
        else
            hit = traceClosestHit(p.tlas, origin, dir, 1e-4f * kUnitsPerMetre, 1e6f * kUnitsPerMetre, p.rtMeshes,
                                  p.rtInstances, p.materials);
        if (bounce > 0 && !inMedium) {
            for (uint k = 0; k < p.lightCount; ++k) {
                GpuLight l = p.lights[k];
                float t, pdf;
                float3 le;
                if (!lightIsArea(l) || !intersectAreaLight(l, origin, dir, hit.hit ? hit.t : 1e30f, t, le, pdf)) continue;
                float w = lastDelta ? 1.f
                                    : powerHeuristic(lastPdf, pdf * lightSelectionPmf(p.lights, p.lightCount, lastPos, k, lastTotal));
                arriving += throughput * le * w;
            }
        }
        if (!hit.hit) {
            if (bounce == 0) return r;
            arriving += throughput * evaluatePhysicalSkyWithCloudsEx(dir, sky, (p.skyFlags & 1u) != 0u,
                                                                    (p.skyFlags & 2u) != 0u ? p.cloudCoverage : 0.f,
                                                                    lastDelta || !hasSun);
            if (bounce == 1) straight = arriving;
            break;
        }
        if (inMedium) throughput *= exp(-sigma * hit.t);
        float3 v = -dir;
        ResolvedSurfaceMaterial rm = resolveMaterialTexturesForView(p.materials[hit.materialIndex], hit.uv, hit.normal,
                                                                    hit.tangent, hit.bitangent, bounce == 0 ? 0.f : 1.f, v);
        OpenPbrSlab bsdf;
        bsdf.mat = rm.mat;
        if (bounce == 0) {
            r.hit = true;
            r.emission = bsdf.emission();
        } else {
            arriving += throughput * bsdf.emission();
        }
        if (bounce == 1) straight = arriving;

        bool sampled = p.lightCount > 0 && !inMedium;
        float total = -1.f;
        if (sampled) {
            float pmf;
            uint k = selectLight(p.lights, p.lightCount, hit.posCamRel, rng.nextFloat(), pmf, total);
            float2 u = rng.nextFloat2();
            if (k != 0xffffffffu && pmf > 0.f) {
                LightSample s = sampleLight(p.lights[k], hit.posCamRel, u);
                float cosine = dot(rm.normal, s.wi);
                if (s.valid && abs(cosine) > 1e-5f) {
                    BsdfEval e = bsdf.evalWithSide(v, s.wi, rm.normal, rm.tangent, rm.bitangent, hit.frontFace);
                    float reach = s.isDelta && s.dist >= kLightInfiniteDistance ? kLightInfiniteDistance
                                                                                : s.dist * (1.f - 1e-4f);
                    if (any(e.f > 0.f) &&
                        !traceShadowRay(p.tlas, offsetRayOrigin(hit.posCamRel, hit.geomNormal, s.wi), s.wi,
                                        1e-4f * kUnitsPerMetre, reach, p.rtMeshes, p.rtInstances, p.materials)) {
                        float w = s.isDelta ? 1.f : powerHeuristic(pmf * s.pdf, e.pdf);
                        float3 light = s.Li * (abs(cosine) * w / (pmf * s.pdf));
                        if (bounce > 0) {
                            arriving += throughput * e.f * light;
                        } else if (cosine < 0.f) {
                            r.light.transmitted += e.f * light;
                        } else {
                            r.direct += e.fDiffuse * light;
                            r.light.specular += max(e.f - e.fDiffuse, 0.f) * light;
                        }
                    }
                }
            }
        }

        float2 u = rng.nextFloat2();
        BsdfSample s = bsdf.sampleWithSide(v, rm.normal, rm.tangent, rm.bitangent, u, rng.nextFloat(), hit.frontFace);
        if (s.pdf <= 0.f || all(s.weight <= 0.f)) break;
        if (bounce > 0) {
            throughput *= s.weight;
        } else if (s.isTransmission) {
            first.transmitted = s.weight;
        } else {
            BsdfEval e = bsdf.evalWithSide(v, s.wi, rm.normal, rm.tangent, rm.bitangent, hit.frontFace);
            first.diffuse = s.weight * saturate(e.fDiffuse / max(e.f, 1e-12f));
            first.specular = s.weight - first.diffuse;
        }
        lastDelta = s.isDelta || !sampled;
        lastPdf = s.pdf;
        lastPos = hit.posCamRel;
        lastTotal = total;
        if (bounce >= 2) {
            float3 carried = throughput * qSum(first);
            float survive = clamp(max(carried.r, max(carried.g, carried.b)), .05f, .95f);
            if (rng.nextFloat() > survive) break;
            throughput /= survive;
        }
        if (s.isTransmission) {
            inMedium = hit.frontFace;
            sigma = inMedium ? computeBeerLambertSigmaA(rm.mat) : float3(0.f);
        }
        origin = offsetRayOrigin(hit.posCamRel, hit.geomNormal, s.wi);
        dir = s.wi;
    }
    if (p.referenceCount == 0) {
        // A rare path that carries far more than the others would show as a spot.
        float3 indirect = arriving - straight;
        float most = max(indirect.r, max(indirect.g, indirect.b));
        if (most > p.maxIndirect) arriving = straight + indirect * (p.maxIndirect / most);
    }
    r.light.diffuse = r.direct + first.diffuse * arriving;
    r.direct += first.diffuse * straight;
    r.light.specular += first.specular * arriving;
    r.light.transmitted += first.transmitted * arriving;
    if (!all(isfinite(qSum(r.light) + r.direct))) {
        r.light = (Radiance)0;
        r.direct = 0.f;
    }
    return r;
}

// One path for each pixel that CyNDL selected.
[shader("compute")]
[numthreads(64, 1, 1)]
void csCyndlTrace(uint3 tid : SV_DispatchThreadID) {
    FrameParams p = pc.params[0];
    if (tid.x >= p.sampleCount) return;
    QualitySample s = {};
    s.pixel = p.picks[tid.x];
    float3 direct = 0.f;
    if (p.surfaces[s.pixel].g.depth > 0.f) {
        RngState rng = RngState(uint2(s.pixel % p.width, s.pixel / p.width), p.frame, 0x43794e44u);
        Traced t = trace(p, uint2(s.pixel % p.width, s.pixel / p.width), rng);
        s.light = t.light;
        direct = t.direct;
    }
    p.samples[tid.x] = s;
    p.direct[tid.x] = direct;
}

// The same paths on every pixel, averaged until the noise is gone. w counts them.
[shader("compute")]
[numthreads(8, 8, 1)]
void csCyndlReference(uint3 tid : SV_DispatchThreadID) {
    FrameParams p = pc.params[0];
    if (tid.x >= p.width || tid.y >= p.height) return;
    uint i = tid.y * p.width + tid.x;
    float4 sum = p.referenceStart == 0 ? float4(0.f) : p.reference[i];
    for (uint k = 0; k < p.referenceCount; ++k) {
        RngState rng = RngState(tid.xy, p.referenceStart + k, 0x52656631u);
        Traced t = trace(p, tid.xy, rng);
        sum += float4(t.emission + qSum(t.light), 1.f);
    }
    p.reference[i] = sum;
}

// The sky stays Cyveyl's.
[shader("compute")]
[numthreads(8, 8, 1)]
void csCyndlCompose(uint3 tid : SV_DispatchThreadID) {
    FrameParams p = pc.params[0];
    if (tid.x >= p.width || tid.y >= p.height) return;
    uint i = tid.y * p.width + tid.x;
    if (p.surfaces[i].g.depth <= 0.f) return;
    float3 light = p.referenceCount > 0 ? p.reference[i].xyz / max(p.reference[i].w, 1.f) : p.image[i].litHDR;
    gStorageTextures[NonUniformResourceIndex(p.hdr)][tid.xy] = float4(light, 1.f);
}
