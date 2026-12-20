// SPDX-License-Identifier: MIT
#pragma once
#include "quality.hpp"
#include "vk.hpp"
namespace cyndl {
struct QualityFrame {
    Extent size;
    BufferSlice surface, samples, hdr, radiance;
    Resolution scale = Resolution::Full;
    uint points = 0, steps = 2;
    bool temporal = true;
    bool cameraMoving = false; // Reuse earlier training examples if temporal and capacity permit.
    // Guided profile only. One direct RGB per sample (part of
    // QualitySample.light.diffuse), and optionally one IndirectGuide per pixel.
    BufferSlice directDiffuse{}, indirectGuide{};
    // Optional guided temporal reconstruction. One Pixel per output pixel,
    // distinct from hdr, radiance and surface. reflections holds ceil(W/2)*ceil(H/2) ReflectionGuide
    // values. Omit reflections to use surface motion only.
    BufferSlice reconstructed{}, reflections{};
    // Optional screen-space output for guided lighting, independent of temporal
    // reconstruction. One Pixel per pixel. May reuse indirectGuide after Resolve.
    // pixelSpread = 2*tan(verticalFov/2)/height for a pinhole camera.
    BufferSlice screenOutput{};
    bool gtao = false, ssgi = false;
    float pixelSpread = 0.f, screenRadius = .45f;
    // Correct hdr, reconstructed and screenOutput with the first `correction`
    // entries of samples, traced with frozen weights or not. Where the traced
    // light and the prediction disagree beyond the noise, as after entering an
    // area the model has not learned, the image follows the samples. radiance
    // is not changed. With more of them than `points`, the training takes its
    // points all over these samples, one in correction / points, and
    // directDiffuse holds one entry per sample. Samples spread over the image
    // are averaged in cells of 4x4 or 8x8 pixels, with 460 bytes of buffers for
    // each cell and 4 for each pixel. One per pixel are filtered per pixel.
    uint correction = 0;
};
// GPU time of each stage of recordLighting, in milliseconds. train covers the
// forward, gradient and backward passes of both networks.
struct QualityTimings {
    float prepare = 0, train = 0, pack = 0, infer = 0, resolve = 0, gather = 0, filter = 0, correct = 0,
          residual = 0;
    float total() const {
        return prepare + train + pack + infer + resolve + gather + filter + correct + residual;
    }
};
// Single queue. Call beginFrame only after the previous submission completes.
// Selection and training must use the same per-pixel surfaces in the same frame.
class VkQualitySession {
  public:
    VkQualitySession(const vk::VkContext&, const QualityConfig&, uint maxPixels, uint maxPoints,
                     const std::filesystem::path& shaderDirectory = {});
    ~VkQualitySession();
    const QualityConfig& config() const;
    vk::VkNetwork& network(uint head);
    uint64_t deviceBytes() const;
    void beginFrame();
    void resetHistory();
    void recordUpload(VkCommandBuffer, const QualityModel&, uint head, StagingRange);
    // points may exceed maxPoints, up to one per pixel, to trace samples for the correction.
    void recordSelect(VkCommandBuffer, Extent, BufferSlice surface, BufferSlice indices, uint points,
                      uint frame, bool mixed = true);
    // points == 0 freezes weights. No tracing or training in that path.
    void recordLighting(VkCommandBuffer, const QualityFrame&);
    BufferSlice inferenceCount() const;
    // Optional timestamps around the stages of recordLighting. beginFrame reads
    // those of the previous frame, so timings() lags one frame behind.
    void setProfiling(bool);
    const QualityTimings& timings() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> p;
};
} // namespace cyndl
