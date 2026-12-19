@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "RX=%~dp0..\..\Rayxel"
set "BIN=%RX%\build\win64-clang-release"
set "APP=%~dp0build\rayxel-hybrid"
set "PATH=%BIN%;%PATH%"
set "RAYXEL_VULKAN_DEVICE_NAME=NVIDIA GeForce RTX 3090"
set "SCENE=sponza"
if /i "%~1"=="jungle" set "SCENE=jungle"
for %%I in ("%APP%\rayxel_sandbox.exe" "%APP%\mods\CyNDL-Jeu.rxmod" "results\game\%SCENE%\selected\model.cyndl" "%RX%\scenes\intel\%SCENE%.rxs" "%BIN%\shaders") do (
    if not exist "%%~I" (
        echo Introuvable : %%~I
        goto failed
    )
)
if /i "%~1"=="--check" exit /b 0
if /i "%~2"=="--check" exit /b 0

cd /d "%APP%" || goto failed
echo RayXel Sandbox - CyNDL Hybrid - %SCENE%
echo Fleches et souris pour bouger, F pour figer, X pour recharger les poids.
set "TEST="
if /i "%~2"=="--present-test" set "TEST=--present-test --frames 6"
if /i "%~2"=="--scene-test" set "TEST=--scene-test"
"%APP%\rayxel_sandbox.exe" --scene "%SCENE%" --mod "%APP%\mods\CyNDL-Jeu.rxmod" --shaders "%BIN%\shaders" --width 1280 --height 720 --dof off --no-validation %TEST%
if errorlevel 1 goto failed
exit /b 0

:failed
echo Echec du lancement de RayXel. Consulte le message ci-dessus.
if not defined TEST pause
exit /b 1
