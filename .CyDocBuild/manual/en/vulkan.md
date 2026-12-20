---
id: vulkan
title: Integrate Vulkan
description: Compile the shaders and record work into host command buffers.
section: Manual
parent: overview
order: 6
revision: 1
---

## Build the optional target {#build}

Use the [same checkout layout](doc:quickstart#build), a Vulkan 1.3 or later runtime and the Slang compiler. Put `slangc` on PATH or set `CYNNL_SLANGC_PATH` to the executable. The integration uses Slang 2026.23.1. Link `cyndl::vk`.

```sh
cmake -S . -B build/vk -G Ninja -DCMAKE_BUILD_TYPE=Release -DCYNDL_ENABLE_VULKAN=ON -DCYNNL_DIR=../CyNNL
cmake --build build/vk --target cyndl_vk --parallel 2
```

## Record the classic path {#record}

1. Include `<cyndl/vk.hpp>`. Match `VkOptions::config` to the model. Size inference and training batches separately. Disable training for a frozen-only session.
2. Keep `VkNdlSession` alive across frames. Once the host fence for the frame slot has completed, call `beginFrame(slot)`.
3. For the initial upload, supply mapped transfer-source storage of at least `network().uploadStagingBytes()`. Record `recordUpload`, flush non-coherent ranges and keep the staging storage alive until completion.
4. For online learning, record `recordTrain` before `recordRenderLighting`. Bind contiguous scalar-layout storage buffers. A GBuffer uses 72 bytes, Sample 128, Lobes 24 and Pixel 16.
5. The host submits the command buffer. Synchronize external consumers, transitions and destruction. Reuse shared session scratch storage in queue order.

## Record the quality path {#quality}

Use `<cyndl/quality_vk.hpp>` and `VkQualitySession`. Call `beginFrame()` only when the previous submission is complete. Select samples with `recordSelect`, trace the selected surfaces in the host, then call `recordLighting` with the same frame. Setting `points = 0` freezes learning. For a guided model, [connect the optional guides](doc:guided#inputs).

To measure the cost of each stage, call `setProfiling(true)`: `recordLighting` then wraps its passes in GPU timestamps, and `timings()` returns those of the previous frame in milliseconds, read by `beginFrame()`. The stages are `prepare`, `train`, `pack`, `infer`, `resolve`, `gather`, `filter`, `correct` and `residual`.

To correct the image where the model has not learned yet, set `QualityFrame::correction` to the number of traced samples to use, taken from the start of `samples`. These are usually the training points of the frame. `recordLighting` compares them with the prediction and adds the difference to `hdr`, `reconstructed` and `screenOutput` where it exceeds the noise. `radiance` and training do not change. With `points = 0`, the correction also works on frozen weights. `correction` may exceed `points`: `recordSelect` accepts up to one point per pixel, training then takes its points all over these samples, one in `correction / points`, and `directDiffuse` holds one entry per sample.
