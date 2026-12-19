# SPDX-License-Identifier: MIT
"""Link a separate Win32 RayXel Sandbox against this checkout of CyNDL."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"RayXel source changed near {old!r}")
    return source.replace(old, new)


def viewer_source(viewer):
    src = viewer.read_text(encoding="utf-8-sig")
    src = replace_once(src, "shotCount = static_cast<rayxel::u32>(shots.size());", """
    std::stable_partition(shots.begin(), shots.end(),
        [](const auto& shot) { return hybrid_viewer::trained(shot.key); });
    shotCount = static_cast<rayxel::u32>(shots.size());
    const auto exeDir = std::filesystem::absolute(argv[0]).parent_path();
    hybrid_viewer::models = exeDir.parent_path().parent_path() / "results/game";""")
    # Keep user saves in the test build. Intel scene lookup still uses RAYXEL_MODS_DIR.
    src = replace_once(src, '''state.modDir = std::filesystem::is_directory("mods") ? std::filesystem::path("mods") :
                   std::filesystem::path(RAYXEL_MODS_DIR);''', 'state.modDir = exeDir / "mods";')
    src = replace_once(src, "bounds = rxs::load(scene, textures, file, stream.get());", """
        bounds = rxs::load(scene, textures, file, stream.get());
        if (shot.id == rayxel::app::Set::Jungle) {
            rayxel::scene::EnvironmentDesc black{};
            black.zenithColor = black.horizonColor = black.groundColor = {};
            scene.setEnvironment(black);
        }""")
    # Switch only after loading succeeded, before the next ensureNdl call.
    src = replace_once(src, "loaded=state.selected;", """loaded=state.selected;
            hybrid_viewer::selectScene(shot.key);""")
    src = replace_once(src, "rayxel::neural::NeuralHub hub;", """hybrid_viewer::selectScene(shots[selected].key);
        rayxel::neural::NeuralHub hub;""")
    src = replace_once(src, "auto captionDof=std::string(title);", """auto captionDof=std::string(title);
        if (active.pipeline() == Pipeline::CyNdl && hybrid_viewer::enabled(rs.ndl)) {
            const auto label = n.freezeWeights ? "Hybrid (fige)" : "Hybrid";
            captionDof.insert(9, std::string(label) + " | " + std::to_string(stats.ndlUpdates) + " MAJ | ");
        }""")
    return src


def hub_source(hub):
    src = hub.read_text(encoding="utf-8-sig")
    # q must match loadHybrid().config() before the cache check on every frame.
    src = replace_once(src, "q.seed = cfg.seed;", """q.seed = cfg.seed;
            const bool hybrid = hybrid_viewer::enabled(cfg);
            if (hybrid) {
                q.emaWarmup = false;
                // The weights are trained on the played area, not on the whole scene.
                static std::filesystem::path seen;
                static cyndl::Bounds trained;
                if (seen != hybrid_viewer::snapshot) {
                    trained = cyndl::QualityModel::snapshotBounds(hybrid_viewer::snapshot);
                    seen = hybrid_viewer::snapshot;
                }
                q.base.bounds = trained;
                q.mlpRate = cyndl::QualityModel::hybridMlpRate;
                q.gridRate = cyndl::QualityModel::hybridGridRate;
                q.rawGradient = false;
            }""")
    src = replace_once(src, "cyndl::QualityModel initial(q);", r"""
            auto initial = hybrid && !keepWeights
                ? cyndl::QualityModel::loadHybrid(hybrid_viewer::snapshot, q)
                : cyndl::QualityModel(q);
            if (hybrid && !keepWeights)
                std::printf("[CyNDL Hybrid] %s\n", hybrid_viewer::snapshot.string().c_str());""")
    return src


def build(rx):
    root = Path(__file__).resolve().parents[1]
    out = root / "build/rayxel-hybrid"
    (out / "mods").mkdir(exist_ok=True, parents=True)
    host = rx / "build/win64-clang-release"
    commands = json.loads((host / "compile_commands.json").read_text())
    target = (host / "build.ninja").read_text().split("build rayxel_sandbox.exe:", 1)[1]
    libs = target.split("LINK_LIBRARIES = ", 1)[1].splitlines()[0].split()
    sandbox = rx / "apps/rayxel_sandbox"
    viewer = sandbox / "main.cpp"
    hub = rx / "src/neural/NeuralHub.cpp"
    objects = []
    for original, source in [(viewer, viewer_source(viewer)), (hub, hub_source(hub))]:
        command = next(e["command"] for e in commands if Path(e["file"]) == original)
        flags = [v.replace('\\"', '"') for v in command.split() if v.startswith(("-I", "-imsvc", "-D"))]
        compiler = Path(command.split()[0])
        local = out / original.name
        local.write_text('#include "rayxel_hybrid.hpp"\n' + source, encoding="utf-8")
        obj = local.with_suffix(".obj")
        subprocess.run([compiler, "/nologo", "/std:c++20", "/EHsc", "/O2", "/MD", "/DNDEBUG",
                        "/utf-8", "/clang:-ffp-contract=off", "-I"+str(root/"include"),
                        "-I"+str(root/"tools"), "-I"+str(original.parent), *flags,
                        "/c", local, "/Fo"+str(obj)], cwd=out, check=True)
        objects.append(obj)
    objects.append(host/"CMakeFiles/rayxel_sandbox.dir/apps/rayxel_sandbox/StudioScenes.cpp.obj")

    def library(name):
        if name.startswith("vendor\\cyndl\\"):
            return root / "build/pretrain" / Path(name).name
        return host/name if (host/name).exists() else name

    exe = out / "rayxel_sandbox.exe"
    subprocess.run([compiler.with_name("lld-link.exe"), "/out:"+str(exe), "/subsystem:console",
                    "/machine:x64", *objects, *(library(k) for k in libs)], cwd=out, check=True)
    shutil.copyfile(rx/"mods/CyNDL-Jeu.rxmod", out/"mods/CyNDL-Jeu.rxmod")
    print(exe)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("rayxel", type=Path)
    build(cli.parse_args().rayxel.resolve())
