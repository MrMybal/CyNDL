# CyNDL dans Cyveyl

Prototype : CyNDL calcule l'éclairage opaque de [Cyveyl](https://github.com/MrMybal/Cyveyl) 2.7 par une extension de rendu. Cyveyl est seulement lu : ni ses sources ni son dossier ne changent.

## Compiler et lancer

Installez le paquet CMake Cyprisme 0.9 depuis [Cyprism](https://github.com/MrMybal/Cyprism). Le projet utilise le dossier voisin `../Cyprism/build/install` par défaut. Pour choisir une autre installation, passez `-DCYPRISME_PREFIX=<dossier>` à CMake.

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
settings.mode = cyveyl::renderer::RenderMode::RasterPure; // ou RasterForward, ou Hybrid
settings.enableOpaqueLighting = false; // CyNDL éclaire les surfaces opaques à la place
settings.enableRayScene = true;        // les rayons dont CyNDL apprend
```

La transparence, le brouillard et les effets d'image restent ceux de Cyveyl et passent par-dessus. Laissez `enableSsr` coupé : ses reflets s'ajouteraient à ceux de CyNDL. Si vous coupez CyNDL avec `lighting.enabled = false`, remettez `enableOpaqueLighting` à `true`, sinon les surfaces sont noires.

L'origine est en centimètres, la boîte en mètres autour d'elle. Les changements de lampes et de ciel sont détectés. Après une coupe de caméra, appelez `cut()`.

## Mesures

RTX 3090, 1920×1080, 512 chemins par pixel pour la référence, qui garde donc un peu de bruit. L'erreur est mesurée sur des blocs de 8×8 pixels.

| Image fixe | Erreur | Image affichée | Lumière totale | GPU |
|---|---:|---:|---:|---:|
| Hybrid + DDGI | 21,7 % | 22,8 dB | 0,79 | 12 ms |
| Path tracer temps réel (ReSTIR, SVGF) | 5,1 % | 29,2 dB | 0,96 | 24 ms |
| CyNDL, 30 images après un réseau vierge | 10,5 % | 27,0 dB | 0,99 | |
| CyNDL, 600 images | 4,4 % | 29,2 dB | 0,98 | 10 ms |

Le temps est celui de l'image entière, dont 0,1 ms pour le ciel et les vecteurs de mouvement de Cyveyl. Avec Cyveyl 2.5, qui calculait aussi son propre éclairage, l'image prenait 16 à 20 ms. Mémoire GPU : 1,0 Go.

## Limites

- Quand une lampe s'éteint ou s'allume, l'image suit dès la première image mais reste tachée environ une demi-seconde : 22 à 26,5 dB sur les images 5 à 30, 26 à 27 dB après 120.
- Les reflets des surfaces presque miroir sont flous.
- La peau, les surfaces translucides et la végétation n'ont pas été essayées.
- Le rendu stéréo garde l'éclairage de Cyveyl.
