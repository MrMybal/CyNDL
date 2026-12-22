# CyNDL dans Cyveyl

Prototype : CyNDL calcule l'éclairage opaque de [Cyveyl](https://github.com/MrMybal/Cyveyl) 2.5 par une extension de rendu. Cyveyl est seulement lu : ni ses sources ni son dossier ne changent.

## Compiler et lancer

Depuis une invite « x64 Native Tools » de Visual Studio, avec Ninja. Le dossier de compilation doit être hors de celui de Cyveyl. Essayé avec Slang 2026.19 pour Cyveyl et 2026.23.1 pour CyNNL.

```powershell
cmake -S integration/cyveyl -B build/cyveyl -G Ninja -DCMAKE_BUILD_TYPE=Release -DCYVEYL_SLANGC_EXECUTABLE=<slangc> -DCYNNL_SLANGC_PATH=<slangc>
```

```powershell
cmake --build build/cyveyl --target cyndl-cyveyl
```

```powershell
build/cyveyl/cyndl-cyveyl.exe still --out build/cyveyl/images
```

`still` compare une image fixe à la référence et aux modes de Cyveyl, `light` éteint, rallume puis déplace une lampe, `motion` déplace la caméra et un objet. Les options sont en tête de `demo.cpp`. Il n'y a pas de fenêtre : le programme écrit des mesures et des images.

## Dans une application

```cpp
cyveyl::rhi::DeviceDesc desc;
auto needs = cyndl::CyveylLighting::request(desc); // à garder autant que le device
// ... créer le device et le renderer ...
cyndl::CyveylLighting lighting({.origin = centre, .bounds = {{-20, -20, -2}, {20, 20, 8}}});
renderer.registerExtension(&lighting, 0);
settings.mode = cyveyl::renderer::RenderMode::RasterPure;
settings.enableDdgi = true; // Cyveyl ne prépare les rayons du mode raster qu'avec le DDGI
```

L'origine est en centimètres, la boîte en mètres autour d'elle. Les changements de lampes et de ciel sont détectés. Après une coupe de caméra, appelez `cut()`.

## Mesures

RTX 3090, 1920×1080, 512 chemins par pixel pour la référence, qui garde donc un peu de bruit. L'erreur est mesurée sur des blocs de 8×8 pixels.

| Image fixe | Erreur | Image affichée | Lumière totale | GPU |
|---|---:|---:|---:|---:|
| Hybrid + DDGI | 21,7 % | 22,8 dB | 0,79 | 13 ms |
| Path tracer temps réel (ReSTIR, SVGF) | 6,2 % | 28,0 dB | 0,95 | 23 à 26 ms |
| CyNDL, 30 images après un réseau vierge | 14,8 % | 25,8 dB | 0,97 | |
| CyNDL, 600 images | 7,2 % | 28,4 dB | 0,98 | 16 à 20 ms |

CyNDL prend 10 à 12 ms de ces 16 à 20 ms. Le reste est surtout l'éclairage de Cyveyl, calculé puis remplacé. Mémoire GPU : 1,1 Go.

## Limites

- Quand une lampe s'éteint ou s'allume, l'image suit dès la première image mais reste tachée environ une demi-seconde : 20 à 25 dB sur les images 5 à 30, 26 dB après 120.
- Les reflets des surfaces presque miroir sont flous.
- La peau, les surfaces translucides et la végétation n'ont pas été essayées.
- Cyveyl n'a pas de réglage pour ne pas calculer son propre éclairage. C'est le seul ajout qui lui serait utile, pour 6 à 8 ms.
