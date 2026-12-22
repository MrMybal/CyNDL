---
id: guided
title: Moving cameras and indirect light
description: Connect diffuse probes, reflection guides, GTAO and SSGI.
section: Manual
parent: quality
order: 5
revision: 1
---

## Separate direct and indirect diffuse light {#inputs}

Enable `separate`, `guided` and `stableDiffuse`. Supply a direct diffuse RGB value for every new training sample, already included in its total diffuse target. An optional `IndirectGuide` per pixel supplies indirect irradiance divided by π for a white diffuse surface, plus confidence. Exclude direct light and visible emission. Set confidence to zero when probes are unavailable.

The host owns the probe grid. Hiding surfaces behind the camera can still influence its estimate. If the stored diffuse estimate drifts, freeze network updates and probe updates together to isolate the cause.

## Reproject a moving highlight {#history}

In `QualitySurface`, motion is previous UV minus current UV. For objects that move, also supply `QualityFrame::displacement`: one Vec3 per pixel, the world position of the surface minus that of the same point in the last frame, zero where nothing moves. Pass it to `recordSelect` as well. Without it, an object that moves by more than about two pixels per frame starts again at each frame, and its noise is not smoothed. For guided temporal reconstruction, supply a separate `QualityFrame::reconstructed` buffer. The optional `ReflectionGuide` adds the displacement of the reflected image relative to the primary surface motion. Use one 16-byte entry per 2 × 2 block, anchored at its top left and rounded up at the edges. Call `resetHistory()` on a cut or incompatible projection.

## Compare screen effects {#screen}

On Vulkan, set `gtao` for contact darkening or `ssgi` for nearby diffuse colour transfer. Both are off by default. Supply `screenOutput` with one Pixel per output pixel, and `pixelSpread = 2 * tan(verticalFovRadians / 2) / height`. The default radius is 0.45 scene units. Preserve the base HDR and reconstructed buffers for comparison.

In a compatible RayXel game profile, use F1 and F2 independently. With an effect enabled, Tab compares the same frame before and after the correction. Move the divider with the right mouse button. Watch the floor as a coloured wall leaves the frame. The local bounce can disappear because the wall is no longer visible.
