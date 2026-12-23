# CyNDL in Cyveyl

Prototype: CyNDL computes the opaque lighting of [Cyveyl](https://github.com/MrMybal/Cyveyl) 2.7 through a render extension. Cyveyl is only read: neither its sources nor its folder change.

## Build and run

Install the Cyprisme 0.9 CMake package from [Cyprism](https://github.com/MrMybal/Cyprism). The project looks in `../Cyprism/build/install` by default. To use another installation, pass `-DCYPRISME_PREFIX=<directory>` to CMake.

From a Visual Studio "x64 Native Tools" prompt, with Ninja. The build directory must be outside Cyveyl's folder. Tried with Slang 2026.19 for Cyveyl and 2026.23.1 for CyNNL.

```powershell
cmake -S integration/cyveyl -B build/cyveyl -G Ninja -DCMAKE_BUILD_TYPE=Release -DCYVEYL_SLANGC_EXECUTABLE=<slangc> -DCYNNL_SLANGC_PATH=<slangc>
```

```powershell
cmake --build build/cyveyl --target cyndl-cyveyl
```

```powershell
build/cyveyl/cyndl-cyveyl.exe still --out build/cyveyl/images
```

`still` compares a still image with the reference and with Cyveyl's modes, `light` switches a lamp off and on, then moves it, `motion` moves the camera and an object. The options are at the top of `demo.cpp`. There is no window: the program writes measurements and images.

## In an application

```cpp
cyveyl::rhi::DeviceDesc desc;
auto needs = cyndl::CyveylLighting::request(desc); // keep it as long as the device
// ... create the device and the renderer ...
cyndl::CyveylLighting lighting({.origin = centre, .bounds = {{-20, -20, -2}, {20, 20, 8}}});
renderer.registerExtension(&lighting, 0);
settings.mode = cyveyl::renderer::RenderMode::RasterPure; // or RasterForward, or Hybrid
settings.enableOpaqueLighting = false; // CyNDL lights the opaque surfaces instead
settings.enableRayScene = true;        // the rays CyNDL learns from
```

Transparency, fog and post-processing stay Cyveyl's and are drawn over it. Leave `enableSsr` off: its reflections would be added to those of CyNDL. If you turn CyNDL off with `lighting.enabled = false`, set `enableOpaqueLighting` back to `true`, otherwise surfaces are black.

The origin is in centimetres, the box in metres around it. Changes of the lamps and the sky are detected. After a camera cut, call `cut()`.

## Measurements

RTX 3090, 1920×1080, 512 paths per pixel for the reference, which therefore keeps some noise. The error is measured on blocks of 8×8 pixels.

| Still image | Error | Displayed image | Total light | GPU |
|---|---:|---:|---:|---:|
| Hybrid + DDGI | 21.7 % | 22.8 dB | 0.79 | 12 ms |
| Real-time path tracer (ReSTIR, SVGF) | 5.1 % | 29.2 dB | 0.96 | 24 ms |
| CyNDL, 30 frames from an untrained network | 10.5 % | 27.0 dB | 0.99 | |
| CyNDL, 600 frames | 4.4 % | 29.2 dB | 0.98 | 10 ms |

The time is that of the whole frame, 0.1 ms of it for Cyveyl's sky and motion vectors. With Cyveyl 2.5, which also computed its own lighting, the frame took 16 to 20 ms. GPU memory: 1.0 GB.

## Limits

- When a lamp is switched, the image follows from the first frame but stays blotchy for about half a second: 22 to 26.5 dB on frames 5 to 30, 26 to 27 dB after 120.
- Reflections on nearly mirror-like surfaces are blurry.
- Skin, translucent surfaces and vegetation have not been tried.
- Stereo rendering keeps Cyveyl's lighting.
