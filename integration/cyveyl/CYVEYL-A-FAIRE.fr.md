# Cyveyl : deux modifications à faire

> **Fait dans Cyveyl 2.6.0** (commits `564fbd0` et `7e61af9`). Ce document est gardé pour ses mesures et ses annexes.

Ce document s'adresse à l'agent qui met à jour Cyveyl (`../Cyveyl`). Il se suffit à lui-même.

Il vient d'un prototype où [CyNDL](README.fr.md) calcule l'éclairage opaque de Cyveyl par une extension de rendu, sans modifier Cyveyl. Deux points sont apparus :

1. **Un réglage pour ne pas calculer l'éclairage opaque.** Une extension qui le remplace paie aujourd'hui les deux : 6 à 8 ms de trop par image.
2. **Un défaut de ReSTIR GI.** Les métaux lisses sont environ trois fois trop sombres en `PathTraceRealtime`. La cause est trouvée, et deux corrections ont été essayées sur une copie des shaders.

Les deux sont indépendantes : faites deux commits. La 2 est la plus courte et corrige un défaut visible, commencez par elle.

Les numéros de ligne valent pour Cyveyl 2.5.0, commit `dc42a62`. Les mesures viennent d'une seule scène et d'une seule carte (RTX 3090).

## 1. Ne pas calculer l'éclairage opaque

### Pourquoi

En `RasterPure`, à 1920×1080, `VisibilityResolve_OpenPBR` prend 6,4 à 7,9 ms, alors que les ombres, les ombres locales, les lumières en grappes et la réfraction sont déjà coupées. En `Hybrid`, `HybridLighting_RayQuery_OpenPBR` prend 10 à 13 ms. L'extension écrase ensuite ce résultat. Aucun réglage de `RenderSettings` ne l'évite.

Le gain réel sera un peu inférieur à ces durées : il reste à écrire le ciel et les vecteurs de mouvement.

### Ce qu'il faut ajouter

**a. Un réglage**, dans `include/cyveyl/renderer/RenderSettings.h` :

```cpp
// Raster modes and Hybrid. false: opaque surfaces are left black for an extension to light
// (RenderStage::OpaqueLighting). Sky, motion vectors and depth are still written.
bool enableOpaqueLighting = true;
```

À `true`, rien ne doit changer. Les modes path tracés l'ignorent.

À `false`, dans `recordRasterLighting` (`src/renderer/Renderer.cpp:6286`) et `recordHybridLighting` (`:5650`) :

- ne plus enregistrer `VisibilityResolve_OpenPBR` (`:6673`), `ForwardPlus_Opaque` (`:6561`) ni `HybridLighting_RayQuery_OpenPBR` ;
- ne plus enregistrer les passes qui ne servent qu'à eux : GTAO, tri des lumières, atlas d'ombres. **Vérifiez leurs autres lecteurs avant** : le brouillard volumétrique lit l'atlas en cascade (`fc.rgCsmAtlasForFog`, `:6067`) et les ombres virtuelles (`:6844`), le SSR lit le GTAO (`:6779`) ;
- enregistrer à la place une passe légère, décrite ci-dessous.

**b. Une passe « ciel et mouvement ».** Les deux passes d'éclairage écrivent aussi deux choses qu'il faut garder :

- le ciel dans l'image HDR (`evaluatePhysicalSkyWithClouds`) ;
- les vecteurs de mouvement (`fc.rgMotion`), ciel compris (`skyMotionVector`).

`csVisibilityMotion`, à la fin de `shaders/cyveyl/raster/VisibilityResolve.slang`, écrit déjà les mêmes vecteurs que `csVisibilityResolve`, mais pas le ciel. Ajoutez une entrée voisine qui écrit aussi l'image HDR : le ciel là où `rawVis == 0`, et `float4(0, 0, 0, 1)` sur les surfaces. Il faut écrire tous les pixels, sinon une image sans extension afficherait de la mémoire non initialisée.

**c. Une étape d'extension**, dans `include/cyveyl/renderer/RenderExtension.h` : `OpaqueLighting = 8u`, `Count = 9u`. Gardez les valeurs existantes. Ajoutez aussi le bit à `RenderStageMask` et mettez `All` à jour.

Elle est appelée juste après l'éclairage opaque, avant la transparence, avec `bb.hdrColorTarget` égal à l'image opaque : `rgOpaqueHdr` (`:6389`) en raster, `rgHybridHdrOut` (`:5663`) en Hybrid. Elle est appelée quelle que soit la valeur du réglage.

Aujourd'hui, la seule étape utilisable est `TransparentAndVolumetric` (`:4475`). Elle arrive trop tard : WBOIT, réfraction, SSR, brouillard et rayons de lumière sont déjà dans l'image, et une extension qui remplace les pixels opaques les efface.

`dispatchExtensions` renvoie un `Status`, mais ces deux fonctions renvoient `void` : il faudra leur faire renvoyer un `Status`. À cette étape, les images de `bb.frameData` ne sont pas encore écrites (`recordFrameGuides` vient après) : dites-le dans le commentaire de l'étape. Dites aussi si le rendu stéréo l'appelle ou non.

**d. Demander la scène de rayons sans DDGI.** En mode raster, le TLAS n'est synchronisé que si `enableDdgi` est actif (`rtSynced`, `:4057`). Une extension doit donc activer un éclairage inutile pour pouvoir lancer des rayons. Ajoutez par exemple `bool enableRayScene = false;`, pris en compte dans `rtSynced` si `rtCapable`. Le DDGI ne coûte qu'environ 0,06 ms dans notre scène : c'est une question de clarté plus que de vitesse. Vous pouvez laisser ce point de côté s'il se complique.

### Terminé quand

- Avec les réglages par défaut, les images sont identiques à avant dans tous les modes.
- Avec `enableOpaqueLighting = false`, en `RasterPure`, `RasterForward` et `Hybrid` : le ciel et les vecteurs de mouvement sont identiques à ceux du réglage à `true`, les surfaces sont noires et les passes citées n'apparaissent plus dans les mesures GPU.
- Un test, par exemple dans `tests/ExtensionHookRegression.cpp`, écrit une couleur à `OpaqueLighting` et vérifie qu'une surface transparente placée devant reste visible, avec WBOIT puis avec la réfraction.
- Le brouillard garde ses ombres quand l'éclairage opaque est coupé.
- Aucune erreur ni aucun avertissement de validation Vulkan.
- Le gain à 1920×1080 est mesuré et noté.

`RenderSettings` et `RenderStage::Count` changent de taille : signalez dans `VERSION.md` et `VERSION.fr.md` qu'il faut recompiler les applications, comme pour la 2.5.0.

## 2. ReSTIR GI assombrit les métaux lisses

### Ce qu'on voit

En `PathTraceRealtime` avec `RestirDiGi` (le défaut), une sphère d'acier (`metallic 1`, `roughness .08`) est presque noire, sauf là où elle reflète quelque chose de très clair. Le path tracer hors ligne et le mode Hybrid la montrent correctement.

### Cause

La réutilisation spatiale de `csRestirGiReuse` (`shaders/cyveyl/pathtracing/RestirGi.slang:271-301`).

Un métal lisse n'a qu'un reflet étroit. L'échantillon d'un pixel voisin tombe presque toujours hors du reflet du pixel courant : sa cible `pHat` vaut environ zéro. Son poids est donc nul, mais son `M` est quand même ajouté. Le résultat final est divisé par la somme des `M` (`W = w_sum / (M * pHat)`), donc jusqu'à cinq fois trop (le pixel et quatre voisins).

Compter ce `M` n'est juste que si le voisin avait une chance de tirer un échantillon utile à ce pixel. C'est la limite connue de la variante « 1/M » : le commentaire de `tests/RestirDiGiRegression.cpp` la dit biaisée, mais le test ne couvre que des surfaces mates, où le biais reste faible.

### Mesures

Luminosité moyenne rapportée au path tracer hors ligne (1,00 = juste), à 1280×720. L'écart entre deux mesures peut atteindre quelques centièmes.

| `RestirGi.slang` | Acier .08 | Or .25 | Plastique .30 | Mur | `RestirGi_SpatioTemporal` |
|---|---:|---:|---:|---:|---:|
| Actuel, avec SVGF | **0,31** | 0,88 | 0,96 | 0,98 | 2,2 ms |
| Actuel, sans SVGF | **0,36** | 0,93 | 0,99 | 1,00 | |
| `enableRestirGi = false`, sans SVGF | 0,98 | 0,99 | 1,00 | 1,00 | |
| Sans réutilisation temporelle, sans SVGF | **0,33** | 0,95 | 1,01 | 1,04 | 1,5 ms |
| Sans réutilisation spatiale, sans SVGF | 0,97 | 0,99 | 1,01 | 1,04 | 0,9 ms |
| Correction A, sans SVGF | 0,97 | 0,97 | 0,99 | 1,00 | 1,8 ms |
| Correction A, avec SVGF | 0,94 | 0,94 | 0,96 | 0,98 | |
| Correction B, sans SVGF | 0,98 | 1,00 | 0,99 | 1,01 | 6,5 ms |
| Correction B, avec SVGF | 0,94 | 0,96 | 0,96 | 0,99 | |

Ni SVGF, ni la réutilisation temporelle, ni ReSTIR DI ne sont en cause : couper la réutilisation de ReSTIR DI ne change rien (0,28 contre 0,29 à 640×360). `RestirPt` n'a pas ce défaut (0,91 à 640×360) : il utilise déjà des poids MIS par paires.

### Corrections essayées

**A. Écarter les voisins incompatibles.** Sur un métal, un voisin dont la direction de reflet s'écarte trop de celle du pixel est ignoré, `M` compris. C'est court et un peu plus rapide qu'aujourd'hui. Limites : le seuil a été choisi à la main, et la règle ne vise que `metallic > .5`. Le reflet d'un vernis ou d'un diélectrique lisse peut souffrir du même défaut, ce qui n'a pas été essayé.

**B. Poids MIS par paires.** C'est la correction de fond, sans seuil ni cas particulier, comme dans `RestirPt.slang`. Elle triple la durée de la passe, car chaque voisin demande deux évaluations de matériau de plus.

Je conseille de commencer par A et de l'essayer aussi sur un vernis lisse et sur un diélectrique lisse. Si l'un des deux reste sombre, passez à B, éventuellement réservée aux surfaces lisses pour limiter son coût. Les deux codes sont en annexe.

`csRestirDiSpatioTemporal` compte les `M` de la même façon. Aucun défaut n'y a été vu ici, avec une lampe sphérique de 12 cm et un soleil. À vérifier en passant, pas à changer sans mesure.

### Terminé quand

- `tests/RestirDiGiRegression.cpp` a une vue C : une sphère métallique lisse (`roughness .08`) dans une pièce fermée et éclairée, comparée au path tracer hors ligne sur les seuls pixels de la sphère. Elle doit échouer avant la correction et passer après, avec une tolérance de 10 %. Attention : dans ce test, `maxBounces` vaut 4 hors ligne pour 3 en temps réel.
- Les vues A et B passent toujours, ainsi que `cyveyl_realtime_pathtrace_regression`, `cyveyl_raster_vs_pathtrace_regression` et `cyveyl_restir_pt_regression`.
- La durée de `RestirGi_SpatioTemporal` avant et après est notée.
- La description en tête de `RestirGi.slang` (« spatial ») et `docs/PathTracingPipeline.md`, s'il en parle, correspondent au nouveau code.

## Vérifier

Dans Cyveyl :

```powershell
python scripts/build.py --preset windows-x64-tests --examples --sandbox --measurements
```

```powershell
python scripts/validate.py --run-examples --run-sandbox-headless
```

La démo de CyNDL compile Cyveyl depuis ses sources, elle reprend donc vos changements. Depuis `CyNDL`, dans une invite « x64 Native Tools » (configuration dans le [README](README.fr.md)) :

```powershell
cmake --build build/cyveyl --target cyndl-cyveyl
```

```powershell
build/cyveyl/cyndl-cyveyl.exe still --size 1920x1080 --paths 512 --out build/cyveyl/verification
```

Comparez `cyveyl-realtime.bmp` à `cyveyl-offline.bmp` : la sphère d'acier est à droite. La scène est dans `demo.cpp`.

## Hors de ce travail

- CyNDL ne change pas ici. Son extension passera à `OpaqueLighting` et à `enableOpaqueLighting = false` une fois Cyveyl à jour.
- Ne changez pas les valeurs par défaut ni le choix de `RestirDiGi` comme technique par défaut.
- Avec SVGF, il reste 3 à 4 % de lumière en moins même après correction. C'est un autre sujet.

## Annexe A : écarter les voisins incompatibles

Dans la boucle spatiale, juste avant la lecture de `nbGi` :

```slang
// A metal has no diffuse lobe: a neighbour that reflects elsewhere cannot have drawn
// a sample for this pixel, and its M would only darken it.
if (surf.emissionAndMeta.w > 0.5) {
    float alpha = primarySurfaceRoughness(surf);
    alpha *= alpha;
    float3 rC = reflect(normalize(surf.posAndDepth.xyz), surf.normalAndMatId.xyz);
    float3 rN = reflect(normalize(nbSurf.posAndDepth.xyz), nbSurf.normalAndMatId.xyz);
    if (1.0 - dot(rC, rN) > alpha * alpha) {
        continue;
    }
}
```

## Annexe B : poids MIS par paires

Remplace tout le bloc « 2. Spatial reuse », lignes 271 à 301 :

```slang
// 2. Spatial reuse with pairwise MIS: each neighbour shares 1/k of the weight with the
//    canonical sample, in proportion to what both targets give to the sample.
uint4 nbSel = p.spatialNeighbours[pixelIdx];
uint count = 0u;
for (uint n = 0u; n < kMaxSpatialNeighbours; ++n) {
    if (nbSel[n] != kNoNeighbour) {
        GpuReservoirGi nbGi = p.curGiReservoirs[nbSel[n]];
        count += uint(nbGi.samplePosAndM.w > 0.0 && nbGi.sampleNormalAndW.w >= 0.0);
    }
}
if (count > 0u) {
    float share = 1.0 / float(count);
    GpuReservoirGi canonical = combined;
    float mC = canonical.samplePosAndM.w;
    GiTargetEval tc = evalGiTarget(surf, bsdf, canonical.samplePosAndM.xyz,
                                   canonical.sampleNormalAndW.xyz,
                                   canonical.sampleRadianceAndSum.rgb);
    float pC = (tc.valid && mC > 0.0 && canonical.sampleRadianceAndSum.w > 0.0)
                   ? luminanceRec709(tc.contrib) : 0.0;
    float misC = 0.0;
    float totalM = mC;
    combined = emptyReservoirGi();
    for (uint n = 0u; n < kMaxSpatialNeighbours; ++n) {
        uint nbIdx = nbSel[n];
        if (nbIdx == kNoNeighbour) {
            continue;
        }
        GpuPrimarySurface nbSurf = p.surfaces[nbIdx];
        GpuReservoirGi nbGi = p.curGiReservoirs[nbIdx];
        float mN = nbGi.samplePosAndM.w;
        if (mN <= 0.0 || nbGi.sampleNormalAndW.w < 0.0) {
            continue;
        }
        totalM += mN;
        OpenPbrSlab nbBsdf =
            primarySurfaceBsdf(nbSurf, p.materials[asuint(nbSurf.normalAndMatId.w)]);
        if (pC > 0.0) {
            float pN = 0.0;
            float J = reconnectionJacobian(nbSurf.posAndDepth.xyz, surf.posAndDepth.xyz,
                                           canonical.samplePosAndM.xyz,
                                           canonical.sampleNormalAndW.xyz);
            if (J > 1.0 / kMaxJacobian && J < kMaxJacobian) {
                GiTargetEval t = evalGiTarget(nbSurf, nbBsdf, canonical.samplePosAndM.xyz,
                                              canonical.sampleNormalAndW.xyz,
                                              canonical.sampleRadianceAndSum.rgb);
                pN = t.valid ? luminanceRec709(t.contrib) * J : 0.0;
            }
            misC += share * (mC * share * pC) / (mC * share * pC + mN * pN);
        }
        if (nbGi.sampleNormalAndW.w > 0.0) {
            float J = reconnectionJacobian(surf.posAndDepth.xyz, nbSurf.posAndDepth.xyz,
                                           nbGi.samplePosAndM.xyz, nbGi.sampleNormalAndW.xyz);
            if (J <= 1.0 / kMaxJacobian || J >= kMaxJacobian) {
                continue;
            }
            GiTargetEval here = evalGiTarget(surf, bsdf, nbGi.samplePosAndM.xyz,
                                             nbGi.sampleNormalAndW.xyz,
                                             nbGi.sampleRadianceAndSum.rgb);
            GiTargetEval there = evalGiTarget(nbSurf, nbBsdf, nbGi.samplePosAndM.xyz,
                                              nbGi.sampleNormalAndW.xyz,
                                              nbGi.sampleRadianceAndSum.rgb);
            float pHere = here.valid ? luminanceRec709(here.contrib) : 0.0;
            float pThere = there.valid ? luminanceRec709(there.contrib) : 0.0;
            float mis = pThere > 0.0
                            ? share * mN * pThere / (mN * pThere + mC * share * pHere * J)
                            : 0.0;
            updateReservoirGi(combined, nbGi.samplePosAndM.xyz, nbGi.sampleNormalAndW.xyz,
                              nbGi.sampleRadianceAndSum.rgb,
                              mis * pHere * nbGi.sampleNormalAndW.w * J, 0.0, rng.nextFloat());
        }
    }
    if (pC > 0.0) {
        float wC = canonical.sampleRadianceAndSum.w / (mC * pC);
        updateReservoirGi(combined, canonical.samplePosAndM.xyz, canonical.sampleNormalAndW.xyz,
                          canonical.sampleRadianceAndSum.rgb, misC * pC * wC, 0.0,
                          rng.nextFloat());
    }
    // The final shading divides by M: the MIS weights already sum to one.
    combined.samplePosAndM.w = totalM;
    combined.sampleRadianceAndSum.w *= totalM;
}
```
