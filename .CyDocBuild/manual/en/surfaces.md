---
id: surfaces
title: Surface and light inputs
description: Supply the G-buffer, train the lobes and compose linear HDR.
section: Manual
parent: overview
order: 2
revision: 1
---

## Prepare one GBuffer per pixel {#fields}

Include `<cyndl/core.hpp>`. Supply world position, positive linear depth, unit world normal and a unit vector from the surface to the eye. Use linear albedo and HDR emission. Check every component for finite values. At depth zero or below, only emission survives.

Set `Config::bounds` around the scene. The network encodes position in this box. The optional contraction changes that mapping. Keep bounds and contraction fixed when you reuse weights.

## Train without multiplying the material twice {#compose}

Each classic `Sample` pairs a surface and light conditions with two RGB targets. Diffuse incident lighting already includes 1/π. Specular radiance excludes Fresnel at the first hit. Leave primary emission out of both targets. `compose` applies the surface response once.

```text
F0 = lerp(0.04, albedo, metallic)
F = F0 + (1 - F0) * (1 - saturate(dot(normal, view)))^5
HDR = albedo * (1 - metallic) * diffuseIncident + F * specularRadiance + emissive
```

## Choose inference resolution {#resolution}

Start with `Resolution::Full`. Half and Quarter divide each axis by two or four, rounding up. Depth and normal differences restrict interpolation. Roughness also affects the specular weight. Pixels that no low-resolution point can light, as those of a cable in front of the sky, get a prediction of their own. In Vulkan they come on top of the reduced image: leave room for them in `VkOptions::maxInferBatchSize`, or they stay black. If a thin highlight disappears, inspect the full-resolution result before increasing network size.
