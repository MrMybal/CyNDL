// SPDX-License-Identifier: MIT
// A room lit by CyNDL inside Cyveyl, without a window. Compares it with the path
// traced image and with Cyveyl's own lighting.
//   cyndl-cyveyl still  [options]   from an untrained network to a still image
//   cyndl-cyveyl light  [options]   the lamp is switched, then moves
//   cyndl-cyveyl motion [options]   the camera and an object move
// Options: --size 1920x1080  --paths 512  --out folder  --flight 1  --points 32768
//          --correction 32768  --scale 1|2|4  --frames 600  --seed 42
//          --clamp 64
//          --cyndl (skips Cyveyl's own modes)  --mode raster|forward|hybrid (under CyNDL)
//          --glass cyndl|refraction|wboit (who draws the glass sphere)
//          --validation
#include "CyndlLighting.h"

#include <cyprisme/cook/Cooker.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

using namespace cyveyl;
using cyskalyr::DVec3;

namespace {

struct Options {
    std::string mode = "still", out, glass = "cyndl";
    u32 width = 1920, height = 1080, paths = 512, flight = 1, frames = 600;
    bool validation = false, only = false;
    renderer::RenderMode under = renderer::RenderMode::RasterPure;
    cyndl::CyveylLightingOptions light;
};

[[noreturn]] void fail(const std::string& what) {
    std::fprintf(stderr, "error: %s\n", what.c_str());
    std::exit(1);
}
void check(const Status& s, const char* what) {
    if (!s) fail(std::string(what) + ": " + s.message);
}
template <class T> T take(Result<T> r, const char* what) {
    check(r.status(), what);
    return r.takeValue();
}

cyprisme::RawMesh finish(cyprisme::RawMesh m) {
    m.materials.push_back({"Mat", cyprisme::SurfaceFlags::DefaultOpaque, .5f, 0u});
    m.submeshes.push_back({0u, 0u, u32(m.indices.size())});
    return m;
}
// One metre wide, centred.
cyprisme::RawMesh cube() {
    cyprisme::RawMesh m;
    const cyskalyr::Vec3 axes[6][3] = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, -1, 0}, {0, 0, 1}},
                                       {{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}}, {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
                                       {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}};
    for (const auto& a : axes) {
        const u32 first = u32(m.positions.size());
        for (int k = 0; k < 4; ++k) {
            const float u = k == 1 || k == 2 ? 1.f : -1.f, v = k > 1 ? 1.f : -1.f;
            m.positions.push_back((a[0] + a[1] * u + a[2] * v) * 50.f);
            m.normals.push_back(a[0]);
            m.uv0.push_back({u * .5f + .5f, v * .5f + .5f});
        }
        for (u32 i : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(first + i);
    }
    return finish(std::move(m));
}
// One metre of radius.
cyprisme::RawMesh sphere() {
    cyprisme::RawMesh m;
    constexpr u32 stacks = 64, slices = 128;
    for (u32 i = 0; i <= stacks; ++i) {
        for (u32 j = 0; j <= slices; ++j) {
            const float a = 3.14159265f * i / stacks, b = 6.2831853f * j / slices;
            const cyskalyr::Vec3 n{std::sin(a) * std::cos(b), std::sin(a) * std::sin(b), std::cos(a)};
            m.positions.push_back(n * 100.f);
            m.normals.push_back(n);
            m.uv0.push_back({float(j) / slices, float(i) / stacks});
        }
    }
    for (u32 i = 0; i < stacks; ++i) {
        for (u32 j = 0; j < slices; ++j) {
            const u32 a = i * (slices + 1) + j, b = a + slices + 1;
            for (u32 v : {a, b, b + 1, a, b + 1, a + 1}) m.indices.push_back(v);
        }
    }
    return finish(std::move(m));
}

// Copies the linear image, once reconstructed, to memory the program can read.
class Reader final : public renderer::IRenderExtension {
  public:
    explicit Reader(const renderer::FlatBufferPasses& passes) : passes_(passes) {}
    bool wanted = false;
    rhi::BufferHandle buffer{};
    std::string_view getName() const noexcept override { return "Reader"; }
    renderer::RenderStageMask getSupportedStages() const noexcept override {
        return renderer::RenderStageMask::PostReconstruction;
    }
    Status recordPasses(renderer::RenderStage, graph::RenderGraph& rg, const renderer::FrameBlackboard& bb) override {
        if (!wanted) return Status::ok();
        const auto info = bb.device->bufferInfo(buffer).value();
        rhi::BufferDesc d{};
        d.size = info.size;
        d.usage = info.usage;
        d.memory = info.memory;
        renderer::TextureToBufferDesc copy{};
        copy.texture = bb.hdrColorTarget;
        copy.buffer = rg.importBuffer("ReaderOutput", buffer, d);
        copy.extent = bb.displayExtent;
        passes_.addTextureToBuffer(rg, "Reader", copy);
        return Status::ok();
    }

  private:
    const renderer::FlatBufferPasses& passes_;
};

using Image = std::vector<float>; // RGBA

struct Room {
    scene::GpuScene& scene;
    scene::MeshHandle box, ball;
    scene::InstanceHandle mover{};
    scene::LightDesc sun{}, lamp{};

    explicit Room(scene::GpuScene& s) : scene(s) {
        cyprisme::CookSettings cook{};
        cook.buildClusterDag = false;
        cook.buildRtMetadata = true;
        box = take(s.uploadAsset(cyprisme::cookMesh(cube(), cook).takeValue().asset, "Box"), "box");
        ball = take(s.uploadAsset(cyprisme::cookMesh(sphere(), cook).takeValue().asset, "Ball"), "ball");
        using B = scene::MaterialBuilder;
        const u32 white = s.addMaterial(B{}.baseColor(.75f, .73f, .70f).roughness(.85f).build());
        const u32 wood = s.addMaterial(B{}.baseColor(.42f, .30f, .20f).roughness(.45f).build());
        const u32 red = s.addMaterial(B{}.baseColor(.65f, .08f, .06f).roughness(.8f).build());
        const u32 green = s.addMaterial(B{}.baseColor(.12f, .45f, .10f).roughness(.8f).build());
        const u32 gold = s.addMaterial(B{}.baseColor(1.f, .78f, .34f).metallic(1).roughness(.25f).build());
        const u32 steel = s.addMaterial(B{}.baseColor(.9f, .9f, .92f).metallic(1).roughness(.08f).build());
        const u32 plastic = s.addMaterial(B{}.baseColor(.05f, .2f, .6f).roughness(.3f).build());
        const u32 glass = s.addMaterial(B{}.baseColor(1, 1, 1).roughness(.05f).transmission(1).build());
        const u32 orange = s.addMaterial(B{}.baseColor(.8f, .35f, .05f).roughness(.6f).build());
        const u32 glow = s.addMaterial(B{}.baseColor(.1f, .1f, .1f).emission(9, 5, 2).build());
        // Inside, x from 0 to 8 m, y from -3 to 3, z from 0 to 3.
        slab({0, -300, -20}, {800, 300, 0}, wood);
        slab({-20, -320, 300}, {820, 320, 320}, white);
        slab({-20, -320, -20}, {820, -300, 300}, red);
        slab({800, -300, -20}, {820, 320, 300}, white);
        slab({-20, -300, -20}, {0, 320, 300}, white);
        slab({0, 300, -20}, {800, 320, 90}, green); // around a window
        slab({0, 300, 220}, {800, 320, 300}, green);
        slab({0, 300, 90}, {350, 320, 220}, green);
        slab({550, 300, 90}, {800, 320, 220}, green);
        slab({790, -60, 180}, {800, 60, 200}, glow);
        (void)s.addInstance({box, {560, -140, 70}, cyskalyr::Quat::fromAxisAngle({0, 0, 1}, .4f), {.7f, .7f, 1.4f}, white});
        (void)s.addInstance({ball, {470, 20, 45}, {}, {.45f, .45f, .45f}, gold});
        (void)s.addInstance({ball, {360, -110, 35}, {}, {.35f, .35f, .35f}, plastic});
        (void)s.addInstance({ball, {400, 160, 32}, {}, {.32f, .32f, .32f}, steel});
        (void)s.addInstance({ball, {290, 70, 28}, {}, {.28f, .28f, .28f}, glass});
        mover = take(s.addInstance({ball, {}, {}, {.25f, .25f, .25f}, orange}), "mover");
        sun.type = scene::LightType::Directional;
        sun.direction = {.25f, .8f, .55f};
        sun.color = {1.f, .93f, .82f};
        sun.intensity = 25;
        lamp.type = scene::LightType::AreaSphere;
        lamp.worldPos = {150, -150, 270};
        lamp.color = {1.f, .85f, .65f};
        lamp.radius = 12;
        lamp.intensity = 25;
        lights();
        place(0);
    }
    void slab(DVec3 lo, DVec3 hi, u32 material) {
        const DVec3 c = (lo + hi) * .5, d = hi - lo;
        (void)scene.addInstance({box, c, {}, {float(d.x) * .01f, float(d.y) * .01f, float(d.z) * .01f}, material});
    }
    void lights() {
        scene.clearLights();
        scene.addLight(sun);
        scene.addLight(lamp);
    }
    void place(double t) {
        scene.updateInstanceTransform(mover, {430 + 110 * std::cos(t), -20 + 110 * std::sin(t), 110 + 30 * std::sin(2 * t)},
                                      {}, {.25f, .25f, .25f});
    }
};

struct App {
    Options o;
    std::shared_ptr<void> needs;
    std::unique_ptr<rhi::Device> device;
    std::unique_ptr<shader::ShaderSystem> shaders;
    renderer::Renderer renderer;
    renderer::FlatBufferPasses flat;
    std::unique_ptr<Reader> reader;
    std::unique_ptr<cyndl::CyveylLighting> cyndl;
    std::unique_ptr<scene::GpuScene> scene;
    std::unique_ptr<Room> room;
    graph::GpuProfiler profiler;
    scene::Camera camera;
    rhi::TextureHandle target{};
    renderer::RenderTargetDesc rt{};
    std::map<std::string, double> passes;
    int timed = 0;

    explicit App(const Options& options) : o(options) {
        rhi::DeviceDesc d{};
        d.applicationName = "CyNDL in Cyveyl";
        d.enableValidation = d.requireValidationLayers = o.validation;
        needs = cyndl::CyveylLighting::request(d);
        device = take(rhi::createVulkanDevice(d), "device");
        shaders = std::make_unique<shader::ShaderSystem>(device.get());
        for (auto dir : {CYVEYL_SHADERS_DIR, CYPRISME_SHADERS_DIR, CYPRISME_SHARED_HEADERS_DIR})
            shaders->addDefaultIncludeDir(dir);
        renderer::RendererDesc r{};
        r.shaderSourceRoot = CYVEYL_SHADERS_DIR;
        r.precompiledSpvDir = CYVEYL_SPIRV_DIR;
        check(renderer.initialize(*device, *shaders, r), "renderer");
        check(flat.initialize(*device, *shaders, CYVEYL_SHADERS_DIR, CYVEYL_SPIRV_DIR), "buffer passes");
        cyndl = std::make_unique<cyndl::CyveylLighting>(o.light);
        check(renderer.registerExtension(cyndl.get(), 0), "CyNDL");
        reader = std::make_unique<Reader>(flat);
        rhi::BufferDesc b{};
        b.size = u64(o.width) * o.height * 16;
        b.usage = rhi::BufferUsage::Storage | rhi::BufferUsage::ShaderDeviceAddress;
        b.memory = rhi::MemoryUsage::GpuToCpu;
        reader->buffer = take(device->createBuffer(b), "read buffer");
        check(renderer.registerExtension(reader.get(), 1), "reader");
        check(profiler.initialize(*device, 128), "profiler");
        rhi::TextureDesc t{};
        t.extent = {o.width, o.height, 1};
        t.format = rhi::Format::RGBA8_UNORM;
        t.usage = rhi::TextureUsage::Storage | rhi::TextureUsage::TransferSrc;
        target = take(device->createTexture(t), "target");
        rt.colorTarget = target;
        rt.extent = {o.width, o.height};
        rt.format = t.format;
        rt.finalLayout = rhi::TextureLayout::TransferSrc;
        scene = std::make_unique<scene::GpuScene>(*device);
        room = std::make_unique<Room>(*scene);
        look(0);
        std::printf("%s, %ux%u\n", device->capabilities().deviceName.c_str(), o.width, o.height);
    }
    ~App() {
        (void)device->waitIdle();
        renderer.unregisterExtension(reader.get());
        renderer.unregisterExtension(cyndl.get());
        cyndl.reset();
        device->destroyBuffer(reader->buffer);
        device->destroyTexture(target);
        profiler.shutdown();
        flat.shutdown();
        renderer.shutdown();
        room.reset();
        scene.reset();
        shaders.reset();
        (void)device->waitIdle();
        if (o.validation)
            std::printf("validation: %llu errors, %llu warnings\n", (unsigned long long)device->validationErrorCount(),
                        (unsigned long long)device->validationWarningCount());
    }
    void look(double t) {
        camera.setPerspective(1.0471976f, o.width, o.height, 5.f);
        const double side = 90 * std::sin(t * .7);
        camera.lookAt({60 + 40 * std::sin(t * .5), side, 165}, {500, side * .3, 105});
    }
    renderer::RenderSettings settings(renderer::RenderMode mode) const {
        renderer::RenderSettings s{};
        s.mode = mode;
        s.enableTaa = s.enableGtao = s.enableBloom = s.enableAutoExposure = false;
        s.exposureBias = -.5f;
        s.maxBounces = o.light.bounces;
        s.framesInFlight = o.flight;
        s.ddgiOriginX = 50, s.ddgiOriginY = -300, s.ddgiOriginZ = 20;
        s.ddgiProbeSpacing = 95;
        return s;
    }
    // The mode under CyNDL.
    renderer::RenderSettings base() const {
        auto s = settings(o.under);
        s.enableOpaqueLighting = false;
        s.enableRayScene = true;
        s.enableScreenSpaceRefraction = o.glass == "refraction";
        s.enableWboit = o.glass == "wboit";
        return s;
    }
    void frame(const renderer::RenderSettings& s, bool time = false) {
        check(renderer.renderFrame(*scene, camera, rt, s, time ? &profiler : nullptr), "frame");
        if (!time) return;
        check(device->waitIdle(), "wait");
        double first = 1e30, last = 0;
        for (const auto& p : take(profiler.resolve(), "timings")) {
            passes[p.name] += p.durationMs;
            first = std::min(first, p.startNs), last = std::max(last, p.endNs);
        }
        passes["= frame"] += (last - first) * 1e-6;
        ++timed;
    }
    Image read(const renderer::RenderSettings& s) {
        reader->wanted = true;
        frame(s);
        reader->wanted = false;
        check(device->waitIdle(), "wait");
        const auto* v = static_cast<const float*>(device->bufferInfo(reader->buffer).value().mappedData);
        return Image(v, v + size_t(o.width) * o.height * 4);
    }
    void save(const std::string& name) {
        if (o.out.empty()) return;
        std::filesystem::create_directories(o.out);
        check(renderer.captureLdrTextureToFile(target, rt.extent, rhi::TextureLayout::TransferSrc,
                                               std::filesystem::path(o.out) / (name + ".bmp")), "save");
    }
    Image reference(const char* name = nullptr) {
        auto s = base();
        const bool was = cyndl->enabled;
        cyndl->enabled = true;
        cyndl->referencePaths = 8;
        cyndl->restartReference();
        while (cyndl->referenceDone() + 8 < o.paths) frame(s);
        Image image = read(s);
        cyndl->referencePaths = 0;
        cyndl->enabled = was;
        cyndl->cut();
        if (name) save(name);
        return image;
    }
    void printPasses(const char* title) {
        std::printf("  %s, GPU ms:", title);
        for (const auto& [name, ms] : passes)
            if (ms / timed > .02) std::printf("  %s %.2f", name.c_str(), ms / timed);
        std::printf("\n");
        passes.clear();
        timed = 0;
    }
};

// The linear errors stop at ten times the mean of the reference: beyond, a few
// highlights would decide alone.
struct Error {
    double relative = 0; // mean absolute difference over the mean of the reference
    double coarse = 0;   // the same on 8x8 averages, blind to noise and to the edges
    double psnr = 0;     // of the displayed range, after x / (1 + x) and gamma
    double level = 0;    // brightness over that of the reference
    double holes = 0;    // share of the 8x8 blocks under a quarter of the reference
    double spots = 0;    // and over twice
};
Error compare(const Image& a, const Image& b, u32 width, u32 height) {
    double diff = 0, sum = 0, total = 0, square = 0, blocks = 0, holes = 0, spots = 0;
    double mean = 0;
    for (size_t i = 0; i < b.size(); i += 4) mean += b[i] + b[i + 1] + b[i + 2];
    const float top = float(10 * mean / (b.size() / 4 * 3));
    const auto shown = [](float v) { return std::pow(std::max(v, 0.f) / (1 + std::max(v, 0.f)), 1 / 2.2f); };
    for (u32 y = 0; y + 8 <= height; y += 8) {
        for (u32 x = 0; x + 8 <= width; x += 8) {
            double block[3] = {}, truth[3] = {};
            for (u32 k = 0; k < 64; ++k) {
                const size_t i = (size_t(y + k / 8) * width + x + k % 8) * 4;
                for (u32 c = 0; c < 3; ++c) {
                    const float u = std::min(a[i + c], top), v = std::min(b[i + c], top), e = shown(u) - shown(v);
                    diff += std::abs(u - v), sum += v, total += u, square += e * e;
                    block[c] += u, truth[c] += v;
                }
            }
            for (u32 c = 0; c < 3; ++c) blocks += std::abs(block[c] - truth[c]);
            const double got = block[0] + block[1] + block[2], due = truth[0] + truth[1] + truth[2];
            holes += got < .25 * due, spots += got > 2 * due;
        }
    }
    const double n = double(width / 8) * (height / 8) * 192;
    return {diff / sum, blocks / sum, -10 * std::log10(square / n), total / sum, holes / (n / 192), spots / (n / 192)};
}
void print(const char* name, const Error& e) {
    std::printf("  %-34s %6.1f %%  %6.1f %%  %5.1f dB  %5.3f  %5.2f %%  %5.2f %%\n", name, 100 * e.relative, 100 * e.coarse, e.psnr,
                e.level, 100 * e.holes, 100 * e.spots);
    std::fflush(stdout);
}
void head(const char* title) {
    std::printf("%s\n  %-34s %8s  %8s  %8s  %5s  %7s  %7s\n", title, "", "error", "8x8", "shown", "level", "holes",
                "spots");
}

void still(App& a) {
    const u32 w = a.o.width, h = a.o.height;
    using M = renderer::RenderMode;
    const Image truth = a.reference("reference");
    head("Against the reference of the same tracer");
    if (!a.o.only) {
        a.cyndl->enabled = false;
        auto s = a.settings(M::PathTraceOffline);
        s.samplesPerPixel = 16;
        for (u32 k = 16; k < a.o.paths; k += 16) a.frame(s);
        print("Cyveyl offline path tracer", compare(a.read(s), truth, w, h));
        a.save("cyveyl-offline");
        const auto native = [&](const char* name, const char* file, renderer::RenderSettings s) {
            for (u32 k = 0; k < 120; ++k) a.frame(s);
            for (u32 k = 0; k < 30; ++k) a.frame(s, true);
            print(name, compare(a.read(s), truth, w, h));
            a.printPasses(name);
            a.save(file);
        };
        auto hybrid = a.settings(M::Hybrid);
        hybrid.enableTaa = true;
        native("Cyveyl Hybrid", "cyveyl-hybrid", hybrid);
        hybrid.enableDdgi = true;
        native("Cyveyl Hybrid + DDGI", "cyveyl-hybrid-ddgi", hybrid);
        auto realtime = a.settings(M::PathTraceRealtime);
        realtime.enableTaa = true;
        native("Cyveyl real-time path tracer", "cyveyl-realtime", realtime);
    }

    a.cyndl->enabled = true;
    a.cyndl->restart();
    auto s = a.base();
    u32 done = 0;
    for (u32 stop : {1u, 10u, 30u, 60u, 120u, 300u, 600u, 1200u}) {
        if (stop > a.o.frames) break;
        while (done + 1 < stop) a.frame(s), ++done;
        const Image image = a.read(s);
        ++done;
        print(("CyNDL, frame " + std::to_string(stop)).c_str(), compare(image, truth, w, h));
        a.save("cyndl-" + std::to_string(stop));
    }
    Error mean{};
    double worst = 0;
    for (u32 k = 0; k < 20; ++k) {
        for (u32 j = 0; j < 9; ++j) a.frame(s);
        const Error e = compare(a.read(s), truth, w, h);
        mean.relative += e.relative / 20, mean.coarse += e.coarse / 20, mean.psnr += e.psnr / 20;
        mean.level += e.level / 20, mean.holes += e.holes / 20, mean.spots += e.spots / 20;
        worst = std::max(worst, e.spots);
    }
    print("CyNDL, mean of the next 200", mean);
    std::printf("  the worst of them has %.2f %% of spots\n", 100 * worst);
    for (u32 k = 0; k < 30; ++k) a.frame(s, true);
    a.printPasses("CyNDL");
    const auto& t = *a.cyndl->timings();
    std::printf("  CyNDL_Lighting: prepare %.2f train %.2f pack %.2f infer %.2f resolve %.2f filter %.2f correct %.2f "
                "residual %.2f\n  GPU memory: %.0f MiB\n",
                t.prepare, t.train, t.pack, t.infer, t.resolve, t.filter, t.correct, t.residual,
                double(a.cyndl->deviceBytes()) / (1 << 20));
    s.enableTaa = true;
    for (u32 k = 0; k < 60; ++k) a.frame(s);
    print("CyNDL with TAA", compare(a.read(s), truth, w, h));
    a.save("cyndl-taa");
}

// How long the image of an earlier light stays. The errors are averages over a
// few frames around each instant, against a reference of the same instant.
void light(App& a) {
    const u32 w = a.o.width, h = a.o.height;
    const auto s = a.base();
    const Image on = a.reference("light-on");
    a.room->lamp.intensity = 0.f;
    a.room->lights();
    const Image off = a.reference("light-off");
    a.room->lamp.intensity = 25;
    a.room->lights();
    a.cyndl->restart();
    for (u32 k = 1; k < 300; ++k) a.frame(s);
    head("The lamp, after 300 frames of learning");
    print("before the switch", compare(a.read(s), on, w, h));
    for (const bool lit : {false, true}) {
        a.room->lamp.intensity = lit ? 25.f : 0.f;
        a.room->lights();
        u32 done = 0;
        for (u32 stop : {1u, 2u, 5u, 15u, 30u, 60u, 120u}) {
            while (done + 1 < stop) a.frame(s), ++done;
            const Image image = a.read(s);
            ++done;
            print(((lit ? "switched on, frame " : "switched off, frame ") + std::to_string(stop)).c_str(),
                  compare(image, lit ? on : off, w, h));
            a.save((lit ? "light-on-" : "light-off-") + std::to_string(stop));
        }
    }
    // The lamp goes round at 1.5 m/s for 60 images a second.
    for (u32 k = 1; k <= 120; ++k) {
        const double t = k * .025 / 1.2;
        a.room->lamp.worldPos = {270 - 120 * std::cos(t), -150 + 120 * std::sin(t), 270};
        a.room->lights();
        if (k < 120) a.frame(s);
    }
    const Image moved = a.read(s);
    a.save("light-moving");
    print("moving lamp, frame 120", compare(moved, a.reference("light-moving-reference"), w, h));
}

// The camera sways and the orange ball goes round, for the frames in flight.
void motion(App& a) {
    const u32 w = a.o.width, h = a.o.height;
    const auto s = a.base();
    head("Moving camera and object, from an untrained network");
    a.cyndl->restart();
    u32 done = 0;
    for (u32 stop : {30u, 60u, 120u, 240u, 480u}) {
        const auto step = [&] {
            ++done;
            a.look(done / 60.);
            a.room->place(done / 30.);
        };
        while (done + 1 < stop) step(), a.frame(s);
        step();
        const Image image = a.read(s);
        a.save("motion-" + std::to_string(stop));
        print(("moving, frame " + std::to_string(stop)).c_str(),
              compare(image, a.reference(("motion-reference-" + std::to_string(stop)).c_str()), w, h));
    }
}

} // namespace

int main(int argc, char** argv) {
    Options o;
    o.light.origin = {400, 0, 0};
    o.light.bounds = {{-4.4f, -3.6f, -.4f}, {4.4f, 3.6f, 3.4f}};
    for (int i = 1; i < argc; ++i) {
        const std::string k = argv[i];
        if (k[0] != '-') {
            o.mode = k;
            continue;
        }
        if (k == "--cyndl") {
            o.only = true;
            continue;
        }
        if (k == "--validation") {
            o.validation = true;
            continue;
        }
        if (++i >= argc) fail(k + " needs a value");
        const char* v = argv[i];
        const u32 n = u32(std::strtoul(v, nullptr, 10));
        if (k == "--size") {
            if (std::sscanf(v, "%ux%u", &o.width, &o.height) != 2) fail("size, as 1920x1080");
        } else if (k == "--paths") o.paths = std::max(8u, n);
        else if (k == "--out") o.out = v;
        else if (k == "--mode") {
            using M = renderer::RenderMode;
            const std::map<std::string, M> modes{{"raster", M::RasterPure}, {"forward", M::RasterForward}, {"hybrid", M::Hybrid}};
            if (!modes.count(v)) fail("mode, as raster, forward or hybrid");
            o.under = modes.at(v);
        } else if (k == "--glass") o.glass = v;
        else if (k == "--flight") o.flight = n;
        else if (k == "--points") o.light.points = n;
        else if (k == "--correction") o.light.correction = n;
        else if (k == "--clamp") o.light.maxIndirect = float(std::atof(v));
        else if (k == "--frames") o.frames = n;
        else if (k == "--seed") o.light.seed = n;
        else if (k == "--scale") o.light.scale = cyndl::Resolution(n);
        else fail("unknown option " + k);
    }
    o.light.maxPixels = o.width * o.height;
    try {
        App app(o);
        if (o.mode == "still") still(app);
        else if (o.mode == "light") light(app);
        else if (o.mode == "motion") motion(app);
        else fail("unknown mode " + o.mode);
    } catch (const std::exception& e) {
        fail(e.what());
    }
}
