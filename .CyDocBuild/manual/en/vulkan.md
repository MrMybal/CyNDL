---
id: vulkan
title: Integrate Vulkan
description: Compile the shaders and record work into host command buffers.
section: Manual
parent: overview
order: 6
revision: 3
---

## Build the optional target {#build}

Use the [same checkout layout](doc:quickstart#build), a Vulkan 1.3 or later runtime and the Slang compiler. Put `slangc` on PATH or set `CYNNL_SLANGC_PATH` to the executable. The integration uses Slang 2026.23.1. Link `cyndl::vk`. Create the device with the `scalarBlockLayout` feature, which the shaders rely on.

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

Use `<cyndl/quality_vk.hpp>` and `VkQualitySession`. Once per frame, call `beginFrame()` when the previous submission is complete. Select samples with `recordSelect`, trace the selected surfaces in the host, then call `recordLighting` with the same frame. Setting `points = 0` freezes learning. For a guided model, [connect the optional guides](doc:guided#inputs).

To keep several frames in flight, give their number as `frameSlots`, the last argument of the constructor. Then call `beginFrame(slot)` once the host fence of the frame that last used this slot has completed. Submit the frames to one queue in the order they are recorded. Buffers that the host writes for a frame, such as `samples`, need one copy per slot.

To measure the cost of each stage, call `setProfiling(true)`: `recordLighting` then wraps its passes in GPU timestamps, and `timings()` returns in milliseconds those of the last frame that used the slot, read by `beginFrame()`. The stages are `prepare`, `train`, `pack`, `infer`, `resolve`, `gather`, `filter`, `correct` and `residual`.

To correct the image where the model has not learned yet, set `QualityFrame::correction` to the number of traced samples to use, taken from the start of `samples`. These are usually the training points of the frame. `recordLighting` compares them with the prediction and adds the difference to `hdr`, `reconstructed` and `screenOutput` where it exceeds the noise. `radiance` and training do not change. With `points = 0`, the correction also works on frozen weights. Reflections and refraction are left as predicted on smooth surfaces, below a roughness of 0.1, and fully corrected from 0.3. `correction` may exceed `points`: `recordSelect` accepts up to one point per pixel, training then takes its points all over these samples, one in `correction / points`, and `directDiffuse` holds one entry per sample.

## Signal a change of lighting {#lighting-change}

The session learns from earlier examples and averages earlier samples. When the lighting changes, they describe a light that is gone. Set `QualityFrame::lightingChange` on that frame:

- `1` when a lamp is switched, an object that lights the scene appears or the sun jumps.
- `.25` on each frame of a gradual change, such as a moving lamp or the time of day.
- `0`, the default, when the lighting does not change.

The weights are kept and continue to learn. Use the signal with `correction`: the corrected image follows the samples from the first frame, while the prediction alone needs tens of frames. After a cut, call `resetHistory()` instead.
