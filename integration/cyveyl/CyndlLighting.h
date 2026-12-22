// SPDX-License-Identifier: MIT
#pragma once
// CyNDL first: volk must come before any other Vulkan header.
#include <cyndl/quality_vk.hpp>

#include <cyveyl/Cyveyl.h>

#include <memory>
#include <vector>

namespace cyndl {

struct CyveylLightingOptions {
    // The learned light is stored around this fixed point of the world, in
    // centimetres. Keep it for as long as the area is played.
    cyskalyr::DVec3 origin{0.0, 0.0, 0.0};
    // Box of the lit area, in metres from the origin, on Cyveyl's axes.
    Bounds bounds{{-5, -5, -1}, {5, 5, 4}};
    Preset preset = Preset::Balanced;
    Resolution scale = Resolution::Half;
    uint maxPixels = 1920 * 1080; // a larger image starts the learning over
    // Many points and one step: the noise of a few points stays in the weights and
    // shows as blotches on smooth surfaces.
    uint points = 32768, steps = 1;
    uint correction = 32768; // traced samples that also correct the image, 0 for none
    uint bounces = 6;
    float maxIndirect = 64; // most light that one path may bring back after its first bounce
    uint seed = 42;
};

// Replaces the opaque lighting of Cyveyl (2.6 or later) with CyNDL. Register it
// with Renderer::registerExtension(), then set in RenderSettings:
//   mode = a raster mode or Hybrid (the path traced modes keep their lighting)
//   enableOpaqueLighting = false, so that Cyveyl does not light the same surfaces
//   enableRayScene = true, for the rays CyNDL learns from
//   enableSsr = false, its reflections would be added to those of CyNDL
// Transparent surfaces, fog and post-processing stay Cyveyl's. Set
// enableOpaqueLighting back to true when `enabled` is false: surfaces are black
// otherwise.
class CyveylLighting final : public cyveyl::renderer::IRenderExtension {
  public:
    explicit CyveylLighting(CyveylLightingOptions options);
    ~CyveylLighting() override;

    // Adds what CyNNL needs to the device Cyveyl is about to create. Keep the
    // result alive for as long as the device.
    [[nodiscard]] static std::shared_ptr<void> request(cyveyl::rhi::DeviceDesc&);

    bool enabled = true;
    bool learning = true;
    // Shows the path-traced reference instead, with this many more paths per
    // pixel on each frame. 0 for CyNDL. Any change of the scene or the camera
    // needs restartReference().
    uint referencePaths = 0;
    void restartReference() { referenceDone_ = 0; }
    uint referenceDone() const { return referenceDone_; }
    // Forget the previous frames, after a cut. What was learned is kept.
    void cut() { cut_ = true; }
    // Forget everything.
    void restart();

    // The change of light found for the last frame. See QualityFrame::lightingChange.
    float lightingChange() const { return change_; }
    // Set to override it, negative to find it from the scene.
    float forcedChange = -1.f;
    uint64_t deviceBytes() const;
    const QualityTimings* timings() const;

    [[nodiscard]] std::string_view getName() const noexcept override { return "CyNDL"; }
    [[nodiscard]] cyveyl::renderer::RenderStageMask getSupportedStages() const noexcept override {
        return cyveyl::renderer::RenderStageMask::OpaqueLighting;
    }
    [[nodiscard]] cyveyl::Status onRegister(cyveyl::renderer::ExtensionContext&) override;
    void onUnregister() override;
    [[nodiscard]] cyveyl::Status recordPasses(cyveyl::renderer::RenderStage, cyveyl::graph::RenderGraph&,
                                              const cyveyl::renderer::FrameBlackboard&) override;
    void onFrameDiscarded(cyveyl::u32) noexcept override { cut_ = true; }

  private:
    enum Pass { Surface, Trace, Reference, Compose, PassCount };
    enum Data { Surfaces, Picks, Samples, Direct, Raw, Lobes, Image, Truth, Displacement, DataCount };

    cyveyl::Status prepare(Extent);
    cyveyl::Status createSession(uint pixels);
    float measureChange(const cyveyl::scene::GpuScene&);
    BufferSlice slice(Data) const;
    void destroyBuffers();

    CyveylLightingOptions options_;
    cyveyl::rhi::Device* device_ = nullptr;
    uint slots_ = 1;
    std::vector<cyveyl::rhi::BufferHandle> params_;
    cyveyl::rhi::PipelineHandle pipelines_[PassCount]{};
    cyveyl::rhi::BufferHandle data_[DataCount]{};
    vk::VkContext context_;
    std::unique_ptr<VkQualitySession> session_;
    uint capacity_ = 0, frame_ = 0, referenceDone_ = 0;
    Extent size_{};
    bool cut_ = false;
    float change_ = 0.f;
    cyskalyr::Mat4 lastView_{};
    cyskalyr::DVec3 lastEye_{};
    std::vector<cyveyl::scene::LightDesc> lastLights_;
    cyveyl::scene::GpuSkyParams lastSky_{};
};

} // namespace cyndl
