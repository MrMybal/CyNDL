---
id: guided
title: Caméra mobile et lumière indirecte
description: Raccorder les sondes diffuses, le suivi des reflets, le GTAO et le SSGI.
section: Manuel
parent: quality
order: 5
sourceRevision: 1
---

## Séparer le diffus direct et indirect {#inputs}

Activez `separate`, `guided` et `stableDiffuse`. Pour chaque nouvel exemple, fournissez le diffus direct RVB déjà compris dans la cible diffuse totale. Un `IndirectGuide` facultatif par pixel fournit l’irradiance indirecte divisée par π sur une surface blanche diffuse, avec un niveau de confiance. Excluez la lumière directe et l’émission visible. Utilisez une confiance nulle si les sondes manquent.

Le moteur gère la grille de sondes. Des surfaces situées derrière la caméra peuvent encore influencer son estimation. En cas de dérive du diffus, figez simultanément les mises à jour du réseau et des sondes pour isoler la cause.

## Reprojeter un reflet en mouvement {#history}

Dans `QualitySurface`, le mouvement vaut les UV précédents moins les UV courants. Pour les objets mobiles, fournissez aussi `QualityFrame::displacement` : un Vec3 par pixel, la position monde de la surface moins celle du même point à l’image précédente, et zéro là où rien ne bouge. Passez-le aussi à `recordSelect`. Sans lui, un objet qui se déplace de plus de deux pixels environ par image repart de zéro à chaque image, et son bruit n’est pas lissé. Pour la reconstruction temporelle guidée, fournissez un tampon `QualityFrame::reconstructed` distinct. Le `ReflectionGuide` facultatif ajoute le déplacement de l’image réfléchie par rapport à celui de la surface primaire. Utilisez une entrée de 16 octets par bloc de 2 × 2, ancrée en haut à gauche, avec arrondi supérieur aux bords. Appelez `resetHistory()` après une coupe ou un changement de projection incompatible.

## Comparer les effets en espace écran {#screen}

Sous Vulkan, activez `gtao` pour les ombres de contact ou `ssgi` pour le transfert local de couleur diffuse. Les deux sont désactivés par défaut. Fournissez un tampon `screenOutput` avec un Pixel par pixel de sortie et `pixelSpread = 2 * tan(verticalFovRadians / 2) / height`. Le rayon par défaut vaut 0,45 unité de scène. Conservez le HDR initial et la reconstruction pour comparer.

Dans un profil Jeu compatible de RayXel, utilisez F1 et F2 indépendamment. Avec un effet actif, Tab compare la même image avant et après correction. Déplacez la séparation au clic droit. Observez le sol lorsqu’un mur coloré quitte le cadre. Le rebond local peut disparaître quand le mur cesse d’être visible.
