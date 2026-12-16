@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "RAYXEL_VULKAN_DEVICE_NAME=NVIDIA GeForce RTX 3090"
echo CyNDL-Jeu - %RAYXEL_VULKAN_DEVICE_NAME% - 640x640 - limite initiale 30 FPS
echo CyNDL - Z = Stabilite temporelle ON/OFF dans Debruitage
echo F1 = GTAO / F2 = SSGI / Tab = comparer avec le rendu sans ces effets, clic droit pour deplacer la limite.
echo F = figer / reprendre les poids et la grille. Espace = pause.
echo Menu CyNDL - Jeu : appliquer la grille GI. 8 = diffus, 9 = reflets, 1 = image.
"build\win64-clang-release\rayxel_sandbox.exe" --live --mod "mods\CyNDL-Jeu.rxmod" --width 640 --height 640 --no-validation
set "result=%errorlevel%"
popd
if not "%result%"=="0" pause
exit /b %result%
