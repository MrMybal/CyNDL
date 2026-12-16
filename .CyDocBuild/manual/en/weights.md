---
id: weights
title: Bake and load weights
description: Choose online learning or a conditioned snapshot and match its configuration.
section: Manual
parent: overview
order: 3
revision: 1
---

## Change the lighting after training {#bake}

`Mode::OnlineLive` learns from the samples supplied during rendering. `Mode::BakedConditioned` additionally takes the sun direction, time of day and four lamp intensities. The `cyndl-bake` tool trains the bundled scene. This short CPU command exercises file creation. Increase coverage and training steps before judging quality.

```sh
./build/cpu/cyndl-bake --backend cpu --preset lite --steps 2 --batch 64 --spp 1 --output build/cpu/example.cyndl
```

## Bake your own scene {#custom}

Link `cyndl::bake` and set `BakeOptions::sampler` in `<cyndl/bake.hpp>`. Fill the requested batch with surface data, light conditions and the two targets. Include the views, sun positions and lamp combinations that the application will show. Hold out other camera paths to check generalization.

## Restore an inference snapshot {#restore}

Use `CpuNdlSession::load(path, expectedConfig)` to reject mismatches. Otherwise read the configuration from the loaded model. The classic snapshot stores FP16 weights and a CRC32. Loading freezes them. Adam state is absent. Format v1 uses view direction. Format v2 can encode reflection direction. Always supply the original view vector in the G-buffer. Only the neural input changes.
