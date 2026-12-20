@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "RX=%~dp0..\..\Rayxel"
set "BIN=%RX%\build\win64-clang-release"
set "APP=%~dp0build\rayxel-hybrid"
set "PATH=%BIN%;%PATH%"
set "RAYXEL_VULKAN_DEVICE_NAME=NVIDIA GeForce RTX 3090"
set "SCENE=sponza"
set "CYNDL_START=hybrid"
set "CYNDL_CORRECTION=1"
set "CYNDL_DENSE=16"
set "MODE=Hybrid, poids de la scene"
set "TEST="
set "CHECK="
for %%A in (%*) do (
    if /i "%%~A"=="jungle" set "SCENE=jungle"
    if /i "%%~A"=="decodeur" set "CYNDL_START=decoder"
    if /i "%%~A"=="decoder" set "CYNDL_START=decoder"
    if /i "%%~A"=="direct" set "CYNDL_START=live"
    if /i "%%~A"=="brut" set "CYNDL_CORRECTION=0"
    if /i "%%~A"=="points" set "CYNDL_DENSE=0"
    if /i "%%~A"=="dense" set "CYNDL_DENSE=16"
    if /i "%%~A"=="dense4" set "CYNDL_DENSE=4"
    if /i "%%~A"=="--check" set "CHECK=1"
    if /i "%%~A"=="--present-test" set "TEST=--present-test --frames 6"
    if /i "%%~A"=="--scene-test" set "TEST=--scene-test"
)
if "%CYNDL_START%"=="decoder" set "MODE=Decodeur general, grilles vierges"
if "%CYNDL_START%"=="live" set "MODE=Direct, poids aleatoires"
set "OTHER=jungle"
if "%SCENE%"=="jungle" set "OTHER=sponza"
for %%I in ("%APP%\rayxel_sandbox.exe" "%APP%\mods\CyNDL-Jeu.rxmod" "results\game\%SCENE%\selected\model.cyndl" "results\game\decoder\%OTHER%\model.cyndl" "%RX%\scenes\intel\%SCENE%.rxs" "%BIN%\shaders") do (
    if not exist "%%~I" (
        echo Introuvable : %%~I
        goto failed
    )
)
if defined CHECK exit /b 0

cd /d "%APP%" || goto failed
echo RayXel Sandbox - CyNDL - %SCENE% - %MODE%
echo Fleches et souris pour bouger, F pour figer, X pour repartir du depart, Entree pour la correction,
echo Retour arriere pour sa densite : 1 pixel sur 16, 1 pixel sur 4, points d'apprentissage.
"%APP%\rayxel_sandbox.exe" --scene "%SCENE%" --mod "%APP%\mods\CyNDL-Jeu.rxmod" --shaders "%BIN%\shaders" --width 1280 --height 720 --dof off --no-validation %TEST%
if errorlevel 1 goto failed
exit /b 0

:failed
echo Echec du lancement de RayXel. Consulte le message ci-dessus.
if not defined TEST pause
exit /b 1
