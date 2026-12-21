---
id: quickstart
title: Compiler et exécuter sur CPU
description: Compiler avec CyNNL 0.4 et produire 14 400 pixels HDR.
section: Manuel
parent: overview
order: 1
sourceRevision: 2
---

## Compiler depuis un dossier vide {#build}

Utilisez un compilateur C++20, CMake 3.23 ou ultérieur, Git et Ninja. Placez les dépôts côte à côte. Les sources acceptent CyNNL 0.4.x. La révision ci-dessous est la 0.4.0. Si vous développez aussi CyNNL, utilisez une copie distincte pour cette dépendance.

```sh
git clone https://github.com/MrMybal/CyNNL.git
git -C CyNNL checkout --detach e2d1a90b2505ab5409361ef04d010060493e0131
git clone https://github.com/MrMybal/CyNDL.git
cd CyNDL
cmake -S . -B build/cpu -G Ninja -DCMAKE_BUILD_TYPE=Release -DCYNDL_ENABLE_VULKAN=OFF -DCYNNL_DIR=../CyNNL
cmake --build build/cpu --parallel 2
ctest --test-dir build/cpu --output-on-failure --parallel 1
```

## Éclairer la scène analytique {#example}

Liez un exécutable C++20 à `cyndl::core`. Chaque itération fournit 216 échantillons supervisés. Le dernier appel divise la largeur et la hauteur d’inférence par deux, puis reconstruit une image de 160 × 90 pixels. L’exemple affiche le nombre de pixels. Huit itérations illustrent l’API et offrent un apprentissage très limité.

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

## Remplacer les données d’exemple {#next}

Lisez `result.pixels[i].litHDR` pour obtenir la couleur linéaire. Le paramètre `true` conserve aussi les deux lobes prédits dans `result.split`. Remplacez la scène analytique par [vos surfaces et vos cibles](doc:surfaces#fields).
