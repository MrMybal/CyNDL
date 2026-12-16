// Orbit regression for RayXel Showcase. Build against either revision, one GPU at a time.
#include <rayxel/RayXel.hpp>
#include <rayxel/render/RenderMode.h>
#include "DisplayPng.h"
#include <iostream>
#include <vector>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>
using namespace rayxel;
static void check(Status s) {
    if (!s)
        throw std::runtime_error(s.message);
}
static double change(const std::vector<u8>& a, const std::vector<u8>& b) {
    double sum = 0;
    for (size_t i = 0; i < a.size(); ++i)
        if (i % 4 != 3)
            sum += std::abs(int(a[i]) - int(b[i]));
    return sum / (a.size() * 0.75);
}
// The orbit targets (0, .96, 0) in a 2 x 2 x 2 room open at +Z. Test
// the first hit, independently of exposure, training, or the wall's colour.
static bool checkWall(const std::string& view, double depth) {
    double expected;
    if (view == "left" || view == "right" || view == "frozen-side")
        expected = 3.35 - 1.0 / (std::cos(.02) * std::sin(1.2));
    else if (view == "above")
        expected = 3.35 - 1.04 / std::sin(1.1);
    else if (view == "below")
        expected = 3.35 - .96 / std::sin(1.1);
    else if (view == "back")
        expected = 3.35 - 1.0 / std::cos(.02);
    else
        return false;
    // At 320 x 320 the centre sample is half a pixel off the optical axis.
    if (!std::isfinite(depth) || std::abs(depth - expected) > .01)
        throw std::runtime_error(view + ": expected opaque wall at " + std::to_string(expected) +
                                 ", got " + std::to_string(depth));
    return true;
}
int main(int argc, char** argv) try {
    if (argc == 3 && std::string(argv[1]) == "--check-depth") {
        std::ifstream log(argv[2]);
        std::string line;
        std::set<std::string> seen;
        while (std::getline(log, line)) {
            std::istringstream row(line);
            std::string view, token;
            if (row >> view >> token && token.starts_with("centerDepth=") && checkWall(view, std::stod(token.substr(12))))
                seen.insert(view);
        }
        if (seen.size() != 6)
            throw std::runtime_error("Missing wall depth observations");
        std::cout << "OK: six opaque wall checks\n";
        return 0;
    }
    if (argc != 4)
        throw std::runtime_error("Expected shader directory, mod and output directory");
    const std::filesystem::path out = argv[3];
    std::filesystem::create_directories(out);
    auto mod = render::RenderMode::loadMod(argv[2]);
    if (!mod)
        throw std::runtime_error(mod.status().message);
    auto rs = mod.value().settings;
    rs.width = rs.height = 320;
    if (rs.ndl.profile != 2 || rs.ndl.points != 8192 || rs.ndl.spp != 1)
        throw std::runtime_error("Use the CyNDL-Reflets mod");
    neural::NeuralDeviceRequest request{};
    rhi::DeviceDesc dd{};
    dd.applicationName = "RayXel CyNDL orbit test";
    dd.headless = true;
    dd.enableValidation = true;
    dd.preferredDeviceIndex = 0;
    dd.hostDeviceRequest = request.callback();
    auto result = rhi::createVulkanDevice(dd);
    if (!result)
        throw std::runtime_error(result.status().message);
    auto device = result.takeValue();
    const auto& gpu = device->capabilities().deviceName;
    if (gpu.find("RTX 3090") == std::string::npos || !request.usable())
        throw std::runtime_error("Expected RTX 3090");
    std::cout << gpu << " validation=" << device->validationEnabled() << std::endl;
    neural::NeuralHub hub;
    check(hub.initialize(*device, request, {-1.2f, -.2f, -1.2f}, {1.2f, 2.2f, 1.2f}));
    scene::Scene scene(*device);
    check(scene::populateNeuralShowcaseScene(scene));
    render::RenderSession session(*device);
    check(session.initialize(argv[1]));
    session.setNeuralHub(&hub);
    unsigned updates = 0;
    auto step = [&](float yaw, float pitch = .02f) {
        rayxel::scene::CameraDesc cam{};
        cam.target = {0, .96, 0};
        cam.position = {3.35 * std::cos(pitch) * std::sin(yaw), .96 + 3.35 * std::sin(pitch),
                        3.35 * std::cos(pitch) * std::cos(yaw)};
        cam.verticalFovDeg = 39;
        scene.setCamera(cam);
        check(session.renderStep(scene, rs));
        if (!rs.neural.freezeWeights)
            updates += 2;
        if (session.stats().ndlUpdates != updates ||
            session.stats().ndlTrainingPaths != (rs.neural.freezeWeights ? 0u : 8192u))
            throw std::runtime_error("Unexpected training reset or ray count");
    };
    auto capture = [&](std::string name = "") {
        std::vector<u8> pixels;
        check(session.readDisplayRgba8(pixels));
        if (!name.empty()) {
            if (!app::saveDisplayPng(session, rs.width, rs.height, (out / (name + ".png")).string()))
                throw std::runtime_error("PNG export failed");
            std::vector<float> depth;
            check(session.readAovRgba32f(render::AovType::Depth, depth));
            double valid = 0;
            for (size_t i = 0; i < depth.size(); i += 4)
                if (depth[i] > .01f && depth[i] < 10)
                    valid++;
            const auto centre = depth.at(4 * (160 * 320 + 160));
            std::cout << name << " centerDepth=" << centre << " hits=" << valid << "\n";
            checkWall(name, centre);
        }
        return pixels;
    };
    for (int i = 0; i < 96; i++)
        step(0);
    auto start = capture("front");
    double flicker = 0, stops = 0;
    for (int i = 0; i < 8; i++) {
        float y = i % 2 ? 0.f : .00005f;
        step(y);
        auto moving = capture(i == 0 ? "moving" : "");
        step(y);
        auto held = capture(i == 0 ? "held" : "");
        flicker += change(moving, held);
    }
    std::cout << "subpixel_stop_mae=" << flicker / 8 << std::endl;
    for (int i = 1; i <= 8; i++) {
        float y = .025f * i;
        step(y);
        auto moving = capture();
        step(y);
        stops += change(moving, capture());
    }
    std::cout << "pan_stop_mae=" << stops / 8 << std::endl;
    for (float side : {1.f, -1.f}) {
        for (int i = 1; i <= 12; ++i)
            step(side * .1f * i);
        capture(side > 0 ? "right" : "left");
        for (int i = 0; i < 4; i++)
            step(side * 1.2f);
        for (int i = 11; i >= 0; --i)
            step(side * .1f * i);
        capture(side > 0 ? "return-right" : "return-left");
    }
    step(0, 1.1f);
    capture("above");
    step(0, -1.1f);
    capture("below");
    step(3.14159265f);
    capture("back");
    step(0);
    auto back = capture("return");
    std::cout << "return_mae=" << change(start, back) << " updates=" << updates << std::endl;
    rs.neural.freezeWeights = true;
    step(1.2f);
    capture("frozen-side");
    step(0);
    capture("frozen-front");
    if (device->validationErrorCount())
        throw std::runtime_error("Vulkan validation failed");
    std::cout << "OK\n";
} catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
