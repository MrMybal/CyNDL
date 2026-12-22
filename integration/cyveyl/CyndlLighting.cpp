// SPDX-License-Identifier: MIT
#include "CyndlLighting.h"

#include <cyveyl/interop/VulkanInterop.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cyndl {
using namespace cyveyl;

namespace {
// As FrameParams in CyndlLighting.slang.
struct FrameParams {
    u64 camera = 0, meshes = 0, instances = 0, clusters = 0, materials = 0, lights = 0, sky = 0;
    u64 rtMeshes = 0, rtInstances = 0;
    u64 surfaces = 0, picks = 0, samples = 0, direct = 0, image = 0, reference = 0, displacement = 0;
    Vec3 eye, advance;
    u32 width = 0, height = 0;
    u32 visibility = 0, tlas = 0, hdr = 0;
    u32 lightCount = 0, sampleCount = 0, bounces = 0, frame = 0;
    u32 skyFlags = 0;
    float cloudCoverage = 0;
    u32 referenceStart = 0, referenceCount = 0;
    float maxIndirect = 0;
};
static_assert(offsetof(FrameParams, maxIndirect) == 16 * 8 + 19 * 4);

constexpr float metres = .01f;
constexpr auto compute = rhi::PipelineStage::ComputeShader;
constexpr auto reads = rhi::AccessFlags::ShaderRead;
constexpr auto writes = rhi::AccessFlags::ShaderRead | rhi::AccessFlags::ShaderWrite;

Status failed(const char* what, const std::exception& e) {
    return Status::error(StatusCode::InternalError, std::string("CyNDL ") + what + ": " + e.what());
}
} // namespace

CyveylLighting::CyveylLighting(CyveylLightingOptions options) : options_(options) {}
CyveylLighting::~CyveylLighting() {
    onUnregister();
}

std::shared_ptr<void> CyveylLighting::request(rhi::DeviceDesc& desc) {
    auto needs = std::make_shared<vk::DeviceRequirements>();
    desc.hostDeviceRequest = [needs](const rhi::HostDeviceQuery& q) {
        rhi::HostDeviceRequest r;
        auto found = vk::queryDeviceRequirements(static_cast<VkInstance>(q.instance),
                                                 static_cast<VkPhysicalDevice>(q.physicalDevice), {},
                                                 reinterpret_cast<PFN_vkGetInstanceProcAddr>(q.getInstanceProcAddr));
        if (!found.ok()) return r;
        *needs = std::move(found.value());
        r.extensions.assign(needs->extensions.begin(), needs->extensions.end());
        r.featureChain = needs->featureChain();
        return r;
    };
    return needs;
}

Status CyveylLighting::onRegister(renderer::ExtensionContext& ctx) {
    device_ = &ctx.device;
    slots_ = ctx.maxFramesInFlight;
    if (!device_->capabilities().hasRayQuery)
        return Status::error(StatusCode::UnsupportedFeature, "CyNDL needs ray queries to learn the light");
    const auto info = interop::vulkanDeviceInfo(*device_);
    ExternalVkContext ext{};
    ext.instance = info.instance;
    ext.physicalDevice = info.physicalDevice;
    ext.device = info.device;
    ext.computeQueueFamilyIndex = info.graphics.familyIndex;
    ext.getInstanceProcAddr = info.getInstanceProcAddr;
    ext.enabledFeatureChain = info.enabledFeatureChain;
    ext.enabledExtensionNames = info.enabledExtensionNames;
    ext.enabledExtensionCount = info.enabledExtensionCount;
    ext.pipelineCache = info.pipelineCache;
    ext.allocationCallbacks = info.allocationCallbacks;
    auto context = vk::VkContext::create(ext);
    if (!context.ok())
        return Status::error(StatusCode::UnsupportedFeature, "CyNNL refused Cyveyl's device: " + context.status().message);
    context_ = std::move(context.value());

    const char* names[PassCount] = {"csCyndlSurface", "csCyndlTrace", "csCyndlReference", "csCyndlCompose"};
    for (uint i = 0; i < PassCount; ++i) {
        shader::ShaderCompileRequest r{};
        r.sourcePath = std::filesystem::path(CYNDL_CYVEYL_SOURCE_DIR) / "CyndlLighting.slang";
        r.entryPoint = names[i];
        r.precompiledSpirvPath = std::filesystem::path(CYNDL_CYVEYL_SPIRV_DIR) / (std::string(names[i]) + ".spv");
        auto shader = ctx.shaderSystem.registerShader(std::string("CyNDL.") + names[i], r);
        if (!shader) return shader.status();
        auto pipeline = device_->createComputePipeline({shader.value(), std::string("CyNDL.") + names[i]});
        if (!pipeline) return pipeline.status();
        pipelines_[i] = pipeline.value();
    }
    for (uint i = 0; i < slots_; ++i) {
        rhi::BufferDesc d{};
        d.size = sizeof(FrameParams);
        d.memory = rhi::MemoryUsage::CpuToGpu;
        d.registerBindless = false;
        d.debugName = "CyNDL.Params";
        auto b = device_->createBuffer(d);
        if (!b) return b.status();
        params_.push_back(b.value());
    }
    return Status::ok();
}

void CyveylLighting::onUnregister() {
    if (!device_) return;
    (void)device_->waitIdle();
    destroyBuffers();
    session_.reset();
    context_ = {};
    for (auto& p : pipelines_) {
        if (p.valid()) device_->destroyPipeline(p);
        p = {};
    }
    for (auto b : params_) device_->destroyBuffer(b);
    params_.clear();
    device_ = nullptr;
}

void CyveylLighting::destroyBuffers() {
    for (auto& b : data_) {
        if (b.valid()) device_->destroyBuffer(b);
        b = {};
    }
    capacity_ = 0;
}

void CyveylLighting::restart() {
    if (!device_) return;
    (void)device_->waitIdle();
    session_.reset();
    destroyBuffers();
    frame_ = referenceDone_ = 0;
}

BufferSlice CyveylLighting::slice(Data d) const {
    const auto b = interop::vulkanBuffer(*device_, data_[d]).value();
    return {b.buffer, b.offset, b.size, b.deviceAddress};
}

uint64_t CyveylLighting::deviceBytes() const {
    uint64_t n = session_ ? session_->deviceBytes() : 0;
    for (auto b : data_)
        if (b.valid()) n += device_->bufferInfo(b).value().size;
    return n;
}
const QualityTimings* CyveylLighting::timings() const {
    return session_ ? &session_->timings() : nullptr;
}

Status CyveylLighting::createSession(uint pixels) {
    QualityConfig q{};
    q.base.preset = options_.preset;
    q.base.bounds = options_.bounds;
    q.base.emaDecay = .985f;
    q.separate = q.guided = q.stableDiffuse = true;
    q.seed = options_.seed;
    try {
        session_ = std::make_unique<VkQualitySession>(context_, q, pixels, options_.points,
                                                      std::filesystem::path{}, slots_);
        session_->setProfiling(true);
        session_->beginFrame(0);
        const QualityModel start(q);
        for (uint i = 0; i < q.count(); ++i) {
            rhi::BufferDesc d{};
            d.size = session_->network(i).uploadStagingBytes();
            d.usage = rhi::BufferUsage::TransferSrc;
            d.memory = rhi::MemoryUsage::CpuToGpu;
            d.registerBindless = false;
            d.debugName = "CyNDL.Upload";
            auto staging = device_->createBuffer(d);
            if (!staging) return staging.status();
            const auto b = interop::vulkanBuffer(*device_, staging.value()).value();
            vk::StagingRange range{{b.buffer, b.offset, b.size}, device_->bufferInfo(staging.value()).value().mappedData};
            const Status done = interop::runOnQueue(*device_, rhi::QueueType::Graphics, [&](VkCommandBuffer cmd) {
                session_->recordUpload(cmd, start, i, range);
            });
            device_->destroyBuffer(staging.value());
            if (!done) return done;
        }
    } catch (const std::exception& e) {
        session_.reset();
        return failed("session", e);
    }
    return Status::ok();
}

Status CyveylLighting::prepare(Extent size) {
    if (size.width != size_.width || size.height != size_.height) cut_ = true, referenceDone_ = 0;
    size_ = size;
    if (session_ && size.count() <= capacity_) return Status::ok();
    (void)device_->waitIdle();
    session_.reset();
    destroyBuffers();
    const uint n = std::max(size.count(), options_.maxPixels);
    const uint traced = std::max(options_.points, options_.correction);
    const u64 bytes[DataCount] = {n * u64(sizeof(QualitySurface)), traced * 4ull, traced * u64(sizeof(QualitySample)),
                                  traced * 12ull, n * 16ull, n * u64(sizeof(Radiance)), n * 16ull, n * 16ull,
                                  n * u64(sizeof(Vec3))};
    const char* names[DataCount] = {"Surfaces", "Picks", "Samples", "Direct", "Raw",
                                    "Lobes", "Image", "Reference", "Displacement"};
    for (uint i = 0; i < DataCount; ++i) {
        rhi::BufferDesc d{};
        d.size = bytes[i];
        d.registerBindless = false;
        d.debugName = std::string("CyNDL.") + names[i];
        auto b = device_->createBuffer(d);
        if (!b) return b.status();
        data_[i] = b.value();
    }
    capacity_ = n;
    return createSession(n);
}

// 1 for a light that is switched, added, removed or thrown elsewhere, .25 on
// each frame of a gradual change, 0 otherwise.
float CyveylLighting::measureChange(const cyveyl::scene::GpuScene& scene) {
    const auto& now = scene.lights();
    const auto& sky = scene.skyParams();
    float change = 0;
    const auto power = [](const cyveyl::scene::LightDesc& l) {
        return l.intensity * std::max({l.color.x, l.color.y, l.color.z});
    };
    if (now.size() != lastLights_.size()) {
        change = 1;
    } else {
        for (size_t i = 0; i < now.size() && change < 1; ++i) {
            const auto &a = now[i], &b = lastLights_[i];
            const float p = power(a), q = power(b), step = std::abs(p - q) / std::max({p, q, 1e-9f});
            const bool positioned = a.type != cyveyl::scene::LightType::Directional;
            const double moved = positioned ? cyskalyr::length(a.worldPos - b.worldPos) : 0.;
            const float turned = cyskalyr::length(cyskalyr::normalize(a.direction) - cyskalyr::normalize(b.direction));
            const bool shape = a.radius != b.radius || a.range != b.range || a.rectHalfWidth != b.rectHalfWidth ||
                               a.rectHalfHeight != b.rectHalfHeight || a.spotOuterConeRad != b.spotOuterConeRad ||
                               a.color.x != b.color.x || a.color.y != b.color.y || a.color.z != b.color.z;
            if (a.type != b.type || step > .2f || moved > 50. || turned > .1f)
                change = 1;
            else if (step > 0 || moved > 0 || turned > 0 || shape)
                change = std::max(change, .25f);
        }
    }
    if (std::memcmp(&sky, &lastSky_, sizeof(sky)) != 0) change = std::max(change, .25f);
    lastLights_ = now;
    lastSky_ = sky;
    return frame_ ? change : 0.f;
}

Status CyveylLighting::recordPasses(renderer::RenderStage stage, graph::RenderGraph& rg,
                                    const renderer::FrameBlackboard& bb) {
    if (stage != renderer::RenderStage::OpaqueLighting || !enabled || bb.isStereo) return Status::ok();
    if (!bb.visibilityBuffer.valid() || !bb.hdrColorTarget.valid() || !bb.rtScene ||
        bb.tlasBindlessIndex == kInvalidBindlessIndex)
        return Status::ok();
    const Extent size{bb.renderExtent.width, bb.renderExtent.height};
    if (Status s = prepare(size); !s) return s;

    const bool reference = referencePaths > 0;
    change_ = measureChange(*bb.scene);
    if (forcedChange >= 0) change_ = forcedChange;
    const auto& view = bb.frameParams.viewProjNoJitter;
    const auto& eye = bb.frameParams.cameraWorldPosition;
    const bool moving = frame_ && (std::memcmp(&view, &lastView_, sizeof(view)) != 0 || eye.x != lastEye_.x ||
                                   eye.y != lastEye_.y || eye.z != lastEye_.z);
    Vec3 advance;
    if (frame_)
        advance = {float(eye.x - lastEye_.x) * metres, float(eye.y - lastEye_.y) * metres,
                   float(eye.z - lastEye_.z) * metres};
    lastView_ = view;
    lastEye_ = eye;
    const bool cut = cut_ || bb.settings->resetAccumulation;
    cut_ = false;

    const uint traced = std::min(std::max(learning ? options_.points : 0u, options_.correction), size.count());
    FrameParams p{};
    const auto tables = bb.scene->gpuBuffers();
    const auto address = [&](Data d) { return device_->getBufferDeviceAddress(data_[d]); };
    p.camera = tables.cameraAddr;
    p.meshes = tables.meshesAddr;
    p.instances = tables.instancesAddr;
    p.materials = tables.materialsAddr;
    p.lights = tables.lightsAddr;
    p.sky = tables.skyAddr;
    p.rtMeshes = bb.rtScene->rtMeshesAddr();
    p.rtInstances = bb.rtScene->rtInstancesAddr();
    p.surfaces = address(Surfaces);
    p.picks = address(Picks);
    p.samples = address(Samples);
    p.direct = address(Direct);
    p.image = address(Image);
    p.reference = address(Truth);
    p.displacement = address(Displacement);
    p.eye = {float(eye.x - options_.origin.x) * metres, float(eye.y - options_.origin.y) * metres,
             float(eye.z - options_.origin.z) * metres};
    p.advance = advance;
    p.width = size.width;
    p.height = size.height;
    p.tlas = bb.tlasBindlessIndex;
    p.lightCount = tables.lightCount;
    p.sampleCount = traced;
    p.bounces = options_.bounces;
    p.frame = frame_;
    p.skyFlags = uint(bb.settings->enableMultiScaleAtmosphere) | uint(bb.settings->enableVolumetricClouds) << 1;
    p.cloudCoverage = bb.settings->cloudCoverage;
    p.referenceStart = referenceDone_;
    p.referenceCount = referencePaths;
    p.maxIndirect = options_.maxIndirect;

    graph::RgBufferHandle data[DataCount];
    const char* names[DataCount] = {"CyndlSurfaces", "CyndlPicks", "CyndlSamples", "CyndlDirect",
                                    "CyndlRaw", "CyndlLobes", "CyndlImage", "CyndlReference",
                                    "CyndlDisplacement"};
    for (uint i = 0; i < DataCount; ++i) {
        const auto info = device_->bufferInfo(data_[i]).value();
        rhi::BufferDesc d{};
        d.size = info.size;
        d.usage = info.usage;
        data[i] = rg.importBuffer(names[i], data_[i], d);
    }
    const auto visibility = bb.visibilityBuffer;
    const auto clusters = bb.visibleClusters;
    const auto hdr = bb.hdrColorTarget;
    const auto params = params_[bb.frameSlot];
    const auto run = [this, params](rhi::CommandList& cmd, Pass pass, uint x, uint y) {
        const u64 push = device_->getBufferDeviceAddress(params);
        cmd.bindComputePipeline(pipelines_[pass]);
        cmd.pushConstants(push);
        cmd.dispatch(x, y, 1);
    };
    const uint tilesX = (size.width + 7) / 8, tilesY = (size.height + 7) / 8;

    rg.addPass(
        "CyNDL_Surface", rhi::QueueType::Graphics,
        [&](graph::PassBuilder& b) {
            b.readSampledTexture(visibility, compute);
            b.readBuffer(clusters, compute, reads);
            b.writeBuffer(data[Surfaces], compute, writes);
            b.writeBuffer(data[Displacement], compute, writes);
        },
        [=, this](const graph::RenderGraphContext& ctx, rhi::CommandList& cmd) mutable {
            p.clusters = device_->getBufferDeviceAddress(ctx.buffer(clusters));
            p.visibility = device_->textureInfo(ctx.texture(visibility)).value().bindlessSampledIndex;
            p.hdr = device_->textureInfo(ctx.texture(hdr)).value().bindlessStorageIndex;
            (void)device_->uploadBuffer(params, &p, sizeof(p));
            run(cmd, Surface, tilesX, tilesY);
        });

    if (reference) {
        referenceDone_ += referencePaths;
        rg.addPass(
            "CyNDL_Reference", rhi::QueueType::Graphics,
            [&](graph::PassBuilder& b) {
                b.readBuffer(data[Surfaces], compute, reads);
                b.writeBuffer(data[Truth], compute, writes);
            },
            [=](const graph::RenderGraphContext&, rhi::CommandList& cmd) { run(cmd, Reference, tilesX, tilesY); });
    } else {
        // Every pass runs after the frame that last used this slot has completed.
        rg.addNativePass(
            "CyNDL_Select", rhi::QueueType::Graphics,
            [&](graph::PassBuilder& b) {
                b.readBuffer(data[Surfaces], compute, reads);
                b.readBuffer(data[Displacement], compute, reads);
                b.writeBuffer(data[Picks], compute, writes);
            },
            [=, this, frame = frame_](const graph::NativePassContext& ctx) {
                session_->beginFrame(ctx.frameSlot);
                if (cut) session_->resetHistory();
                if (traced)
                    session_->recordSelect(interop::vulkanCommandBuffer(ctx.commandList), size, slice(Surfaces),
                                           slice(Picks), traced, frame, true, slice(Displacement));
            });
        if (traced)
            rg.addPass(
                "CyNDL_Trace", rhi::QueueType::Graphics,
                [&](graph::PassBuilder& b) {
                    b.readBuffer(data[Surfaces], compute, reads);
                    b.readBuffer(data[Picks], compute, reads);
                    b.writeBuffer(data[Samples], compute, writes);
                    b.writeBuffer(data[Direct], compute, writes);
                },
                [=](const graph::RenderGraphContext&, rhi::CommandList& cmd) { run(cmd, Trace, (traced + 63) / 64, 1); });
        QualityFrame f{};
        f.size = size;
        f.surface = slice(Surfaces);
        f.samples = slice(Samples);
        f.directDiffuse = slice(Direct);
        f.hdr = slice(Raw);
        f.radiance = slice(Lobes);
        f.reconstructed = slice(Image);
        f.scale = options_.scale;
        f.points = learning ? std::min(options_.points, traced) : 0;
        f.steps = options_.steps;
        f.cameraMoving = moving;
        f.correction = options_.correction ? traced : 0;
        f.lightingChange = change_;
        f.displacement = slice(Displacement);
        rg.addNativePass(
            "CyNDL_Lighting", rhi::QueueType::Graphics,
            [&](graph::PassBuilder& b) {
                for (auto d : {Surfaces, Samples, Direct, Displacement}) b.readBuffer(data[d], compute, reads);
                for (auto d : {Raw, Lobes, Image}) b.writeBuffer(data[d], compute, writes);
            },
            [=, this](const graph::NativePassContext& ctx) {
                session_->recordLighting(interop::vulkanCommandBuffer(ctx.commandList), f);
            });
        ++frame_;
    }
    rg.addPass(
        "CyNDL_Compose", rhi::QueueType::Graphics,
        [&](graph::PassBuilder& b) {
            b.readBuffer(data[Surfaces], compute, reads);
            b.readBuffer(data[reference ? Truth : Image], compute, reads);
            b.writeStorageTexture(hdr);
        },
        [=](const graph::RenderGraphContext&, rhi::CommandList& cmd) { run(cmd, Compose, tilesX, tilesY); });
    return Status::ok();
}

} // namespace cyndl
