---
id: quickstart
title: Build and run on CPU
description: Build against CyNNL 0.4 and produce 14,400 HDR pixels.
section: Manual
parent: overview
order: 1
revision: 2
---

## Build from a clean directory {#build}

Use a C++20 toolchain, CMake 3.23 or later, Git and Ninja. Put both repositories side by side. The source accepts CyNNL 0.4.x. The revision below is 0.4.0. Use a separate dependency checkout if you also work on CyNNL.

```sh
git clone https://github.com/MrMybal/CyNNL.git
git -C CyNNL checkout --detach e2d1a90b2505ab5409361ef04d010060493e0131
git clone https://github.com/MrMybal/CyNDL.git
cd CyNDL
cmake -S . -B build/cpu -G Ninja -DCMAKE_BUILD_TYPE=Release -DCYNDL_ENABLE_VULKAN=OFF -DCYNNL_DIR=../CyNNL
cmake --build build/cpu --parallel 2
ctest --test-dir build/cpu --output-on-failure --parallel 1
```

## Shade the analytical scene {#example}

Link a C++20 executable to `cyndl::core`. Each iteration supplies 216 supervised samples. The last call uses half the width and height for inference, then reconstructs a 160 × 90 image. The example prints the pixel count. Eight iterations illustrate the API and provide very limited training.

```cpp
#include <cyndl/core.hpp>
#include <cyndl/scene.hpp>
#include <iostream>

int main() {
    const cyndl::Extent size{160, 90};
    const auto g = cyndl::scene::gbuffer(size);
    const auto light = cyndl::scene::lighting(0.5f);
    cyndl::CpuNdlSession model({cyndl::Preset::Lite});
    for (unsigned frame = 0; frame < 8; ++frame) {
        const auto batch = cyndl::scene::samples(g, light, 216, frame);
        model.train(batch);
    }
    const auto result = model.renderLighting(size, g, light,
                                            {cyndl::Resolution::Half, true});
    std::cout << result.pixels.size() << " HDR pixels\n";
    return result.pixels.size() == size.count() ? 0 : 1;
}
```

## Replace the example data {#next}

Read `result.pixels[i].litHDR` for linear colour. The `true` flag also keeps the two predicted lobes in `result.split`. Replace the analytical scene with your [surface data and targets](doc:surfaces#fields).
