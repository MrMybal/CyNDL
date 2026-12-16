// CPU-only mod parser regression. Link against RayXelCore. Never creates a device.
#include <rayxel/render/RenderMode.h>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) try {
    using namespace rayxel::render;
    if (argc != 3)
        throw std::runtime_error("Expected a mods directory and a temporary .rxmod path");
    const std::filesystem::path dir = argv[1], scratch = argv[2];
    if (std::filesystem::exists(scratch))
        throw std::runtime_error("Scratch path already exists");
    auto read = [](const auto& file) {
        auto result = RenderMode::loadMod(file);
        if (!result)
            throw std::runtime_error(result.status().message);
        return result.takeValue();
    };
    auto game = read(dir / "CyNDL-Jeu.rxmod");
    const auto& g = game.settings.ndl;
    if (game.pipeline() != Pipeline::CyNdl || g.profile != 3 || !g.grid || g.points != 4096 ||
        g.spp != 1 || game.settings.ndlScale != 2 || !g.temporal || !g.mixed || game.finalFrame ||
        g.gtao || g.ssgi || g.screenLighting())
        throw std::runtime_error("Game defaults");
    if (game.setNdlOption("gtao", "2") || game.setNdlOption("ssgi", "-1") || g.screenLighting())
        throw std::runtime_error("Invalid screen-space switches accepted");
    for (unsigned mask : {1u, 3u, 2u, 0u, 3u}) {
        if (!game.setNdlOption("gtao", (mask&1) ? "1" : "0") ||
            !game.setNdlOption("ssgi", (mask&2) ? "1" : "0") ||
            g.gtao != bool(mask&1) || g.ssgi != bool(mask&2) ||
            g.screenLighting() != bool(mask) || !g.grid || !g.temporal || !game.validate())
            throw std::runtime_error("Screen-space combination");
    }
    if (game.setNdlOption("grid", "2") || !g.grid || !game.setNdlOption("grid", "0") || g.grid)
        throw std::runtime_error("Grid option");
    if (!game.saveMod(scratch))
        throw std::runtime_error("Cannot save test mod");
    auto copy = read(scratch);
    if (copy.settings.ndl.grid || copy.settings.ndl.profile != 3 || copy.settings.ndl.points != g.points ||
        !copy.settings.ndl.gtao || !copy.settings.ndl.ssgi)
        throw std::runtime_error("Mod round trip");
    auto split = read(dir / "CyNDL-Reflets.rxmod");
    if (split.settings.ndl.profile != 2 || split.settings.ndl.points != 8192 || split.settings.ndl.screenLighting())
        throw std::runtime_error("Split reference");
    std::cout << "OK game defaults, four GTAO/SSGI combinations, grid, saved settings and split reference\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
