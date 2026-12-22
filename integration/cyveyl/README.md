# CyNDL in Cyveyl

Prototype: CyNDL computes the opaque lighting of [Cyveyl](https://github.com/MrMybal/Cyveyl) 2.5 through a render extension. Cyveyl is only read: neither its sources nor its folder change.

## Build and run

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
settings.mode = cyveyl::renderer::RenderMode::RasterPure;
settings.enableDdgi = true; // Cyveyl only prepares rays in raster mode for DDGI
```

The origin is in centimetres, the box in metres around it. Changes of the lamps and the sky are detected. After a camera cut, call `cut()`.

## Measurements

RTX 3090, 1920×1080, 512 paths per pixel for the reference, which therefore keeps some noise. The error is measured on blocks of 8×8 pixels.

| Still image | Error | Displayed image | Total light | GPU |
|---|---:|---:|---:|---:|
| Hybrid + DDGI | 21.7 % | 22.8 dB | 0.79 | 13 ms |
| Real-time path tracer (ReSTIR, SVGF) | 6.2 % | 28.0 dB | 0.95 | 23 to 26 ms |
| CyNDL, 30 frames from an untrained network | 14.8 % | 25.8 dB | 0.97 | |
| CyNDL, 600 frames | 7.2 % | 28.4 dB | 0.98 | 16 to 20 ms |

CyNDL takes 10 to 12 of these 16 to 20 ms. The rest is mostly Cyveyl's own lighting, computed and then replaced. GPU memory: 1.1 GB.

## Limits

- When a lamp is switched, the image follows from the first frame but stays blotchy for about half a second: 20 to 25 dB on frames 5 to 30, 26 dB after 120.
- Reflections on nearly mirror-like surfaces are blurry.
- Skin, translucent surfaces and vegetation have not been tried.
- Cyveyl has no setting to skip its own lighting. It is the only addition that would help it, for 6 to 8 ms.
