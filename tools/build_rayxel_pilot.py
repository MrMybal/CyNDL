# SPDX-License-Identifier: MIT
"""Compile a local, instrumented headless RayXel client. The host checkout is read-only."""
import argparse
import json
from pathlib import Path
import subprocess

cli = argparse.ArgumentParser()
cli.add_argument("rayxel", type=Path)
args = cli.parse_args()
root = Path(__file__).resolve().parents[1]
rx = args.rayxel.resolve()
build = rx / "build/win64-clang-release"
out = root / "build/pilot"
out.mkdir(exist_ok=True, parents=True)
commands = json.loads((build / "compile_commands.json").read_text())
libs = (build / "build.ninja").read_text().split("build rayxel_cli.exe:",1)[1].split(
    "LINK_LIBRARIES = ",1)[1].splitlines()[0].split()


def rewrite(code, key, new):
    if code.count(key) != 1:
        raise ValueError(f"RayXel source changed near {key}")
    return code.replace(key, new)


session = (rx / "src/render/RenderSession.cpp").read_text(encoding="utf-8-sig")
session = rewrite(session, "d.usage = extra | rhi::BufferUsage::Storage",
                  "d.usage = extra | rhi::BufferUsage::TransferSrc | rhi::BufferUsage::Storage")
session = rewrite(session, "if (ndlPoints) dispatchNdl(pipeNdlTargets_", """
        extern neural::NdlBuffers pilotBuffers;
        pilotBuffers = ndlBuffers_;
        if (ndlPoints) dispatchNdl(pipeNdlTargets_""")
# Change the PT random stream for the held-out reference captures only.
session = rewrite(session, "p.sampleIndex = ndlFrame;",
                  "extern u32 pilotSalt; p.sampleIndex = ndlFrame + pilotSalt;")
session = rewrite(session, "if (auto st = neuralHub_->selectNdl(*cmd, ndlBuffers_, settings.width, settings.height, ndlPoints,",
    """extern std::vector<u32> pilotTile;
        if (auto st = neuralHub_->selectNdl(*cmd, ndlBuffers_, settings.width, settings.height, pilotTile.empty()? ndlPoints : 0u,""")
session = rewrite(session, "// Transition all AOV + display textures to General layout", """
    extern std::vector<u32> pilotTile;
    if (!pilotTile.empty()) {
        if (auto st = device_.uploadBuffer(ndlBuffers_.lobes,pilotTile.data(),pilotTile.size()*4); !st) return st;
        rhi::BarrierBatch sync{};
        sync.memoryBarriers.push_back({rhi::PipelineStage::Transfer,rhi::AccessFlags::TransferWrite,
                                      rhi::PipelineStage::ComputeShader,rhi::AccessFlags::ShaderRead});
        cmd->pipelineBarrier(sync);
    }
    // Transition all AOV + display textures to General layout""")
(out / "RenderSession.cpp").write_text(session, encoding="utf-8")
hub = (rx / "src/neural/NeuralHub.cpp").read_text(encoding="utf-8-sig")
# Experiments only: train and run with the bounds of the played area.
hub = rewrite(hub, "        switch (model) {\n        case NdlModel::Lite: options.config.preset",
              """        if (const char* v = std::getenv("CYNDL_BOUNDS")) {
            auto& b = options.config.bounds;
            std::sscanf(v, "%f %f %f %f %f %f", &b.lo.x, &b.lo.y, &b.lo.z, &b.hi.x, &b.hi.y, &b.hi.z);
        }
        switch (model) {
        case NdlModel::Lite: options.config.preset""")
hub = rewrite(hub, "q.seed = cfg.seed;", """q.seed = cfg.seed;
            extern std::string pilotModel;
            extern bool pilotHybrid;
            extern float pilotMlpRate;
            q.emaWarmup = !pilotHybrid;
            if (pilotHybrid) q.rawGradient = false;
            else if (const char* v = std::getenv("CYNDL_RAW_GRADIENT")) q.rawGradient = v[0] != '0';
            if (const char* v = std::getenv("CYNDL_EMA_DECAY")) q.base.emaDecay = std::stof(v);
            if (pilotHybrid) q.gridRate = cyndl::QualityModel::hybridGridRate;
            if (const char* v = std::getenv("CYNDL_GRID_RATE")) q.gridRate = std::stof(v);
            if (pilotHybrid) q.mlpRate = pilotMlpRate;
            if (!pilotModel.empty()) {
                static const auto trained = cyndl::QualityModel::snapshotBounds(pilotModel);
                q.base.bounds = trained;
            }""")
hub = rewrite(hub, "cyndl::QualityModel initial(q);", """
            auto initial = pilotModel.empty() ? cyndl::QualityModel(q) :
                (pilotHybrid ? cyndl::QualityModel::loadHybrid(pilotModel, q, pilotMlpRate, q.gridRate)
                             : cyndl::QualityModel::load(pilotModel, q));""")
(out / "NeuralHub.cpp").write_text("#include <cstdio>\n#include <cstdlib>\n#include <string>\n" + hub, encoding="utf-8")
src = root / "tools/rayxel_pilot.cpp"
cmd = next(e["command"] for e in commands if e["file"].endswith("RenderSession.cpp"))
# Reuse the include paths and just the macros needed for this local build.
flags = [v for v in cmd.split() if v.startswith(("-I", "-imsvc", "-D"))]
flags = [v.replace('\\"','"') for v in flags]
common = [cmd.split()[0], "/nologo", "/std:c++20", "/EHsc", "/O2", "/MD", "/DNDEBUG",
          "/utf-8", "/clang:-ffp-contract=off", "-I"+str(root/"include"), "-I"+str(rx/"apps"), *flags]
objects = []
for path in (out/"RenderSession.cpp", out/"NeuralHub.cpp", src):
    obj = out / (path.stem + ".obj")
    subprocess.run([*common, "/c", str(path), "/Fo"+str(obj)], check=True, cwd=out)
    objects.append(obj)

def library(name):
    if name.startswith("vendor\\cyndl\\"):
        return root / "build/pretrain" / Path(name).name
    return build/name if (build/name).exists() else name

subprocess.run(["lld-link", "/out:"+str(out/"pilot.exe"), "/subsystem:console", "/machine:x64",
                *objects, *(library(k) for k in libs)], cwd=out, check=True)

