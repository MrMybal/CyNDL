// SPDX-License-Identifier: MIT
#pragma once
#include "rayxel/neural/NeuralHub.h"
#include <filesystem>
#include <string_view>

// The Win32 sandbox uses a single render thread and one active scene.
namespace hybrid_viewer {
inline std::filesystem::path models;
inline std::filesystem::path snapshot;

inline bool trained(std::string_view key) {
    return key == "sponza" || key == "jungle";
}

inline void selectScene(std::string_view key) {
    snapshot = trained(key) ? models / key / "selected" / "model.cyndl" : std::filesystem::path{};
}

inline bool enabled(const rayxel::neural::NdlSettings& cfg) {
    return !snapshot.empty() && cfg.profile == 3 &&
           cfg.model == rayxel::neural::NdlModel::Balanced && cfg.logHDR && cfg.seed == 42;
}
} // namespace hybrid_viewer
