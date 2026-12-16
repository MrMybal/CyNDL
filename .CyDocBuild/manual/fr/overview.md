---
id: overview
title: Éclairer une image
description: Choisir un modèle et comparer les reflets à une image calculée par path tracing.
section: Manuel
order: 0
sourceRevision: 1
---

## Quel modèle pour votre scène ? {#choose}

CyNDL reçoit la première surface visible de chaque pixel et estime la lumière qui lui parvient. Le moteur fournit la visibilité et, pendant l’apprentissage, des échantillons d’éclairage. Une fois les poids figés, il peut afficher de nouvelles images sans produire de chemins d’apprentissage supplémentaires.

- Pour une première intégration, [entraîner le modèle classique sur CPU](doc:quickstart#example).
- Pour un niveau fixe avec soleil et lampes variables, [préparer un modèle conditionné](doc:weights#bake).
- Pour le verre, [séparer les reflets et la transmission du diffus](doc:quality#profiles).
- Pour une caméra mobile, [guider le diffus et reconstruire l’image](doc:guided#inputs).

## Observer le reflet de la sphère {#compare}

Déplacez la séparation sur le grand panneau métallique. Comparez le reflet de la sphère en verre et la tache lumineuse près du sol. Le modèle à deux réseaux retrouve les grandes variations de couleur, mais perd une partie des détails du reflet. La référence utilise 512 échantillons par pixel et OIDN. Ces deux rendus de 512 × 512 pixels montrent la même vue de Showcase dans RayXel.

```image
{"id":"showcase","src":"assets/images/showcase.png","compare":"assets/images/reference.png","alt":"RayXel Showcase avec deux réseaux CyNDL et référence path tracée","controls":"minimal","labels":["CyNDL","Réf. 512 + OIDN"]}
```
