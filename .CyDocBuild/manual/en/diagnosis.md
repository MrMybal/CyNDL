---
id: diagnosis
title: Diagnose an image
description: Isolate model, material, temporal and performance problems.
section: Manual
parent: overview
order: 7
revision: 1
---

## Start with a fixed view {#image}

| Symptom | First check |
| --- | --- |
| Very dark diffuse surfaces | Check depth sign and remove any second albedo multiplication. |
| Excessive brightness near lights | Remove primary emission from targets and direct light from the guide. |
| Ghosts after a cut | Reset history and check the sign of motion vectors. |
| Flicker only while learning | Freeze weights and compare identical poses before adjusting temporal filtering. |
| Wrong weights or rejected upload | Match preset, bounds, mode, direction and quality profile. |
| Missing SPIR-V | With embedding off, distribute the matching shader directory and set `VkOptions::shaderDirectory`. |

## Compare the same work {#time}

Measure primary visibility, training rays, updates and inference separately. In `docs/comparaison-pt.csv`, `pt16_ms` covers full-frame path tracing at 16 samples per pixel. `online_total_ms` includes targets and updates. `baked_ms` uses frozen weights. The older `trace_ms` in `docs/benchmarks.csv` covers only sparse training paths. Compare image errors and timing together.
