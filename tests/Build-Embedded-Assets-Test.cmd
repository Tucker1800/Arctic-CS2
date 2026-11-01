@echo off
setlocal
cd /d "%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "ARCTIC_VS=%%i"
if not defined ARCTIC_VS exit /b 1
call "%ARCTIC_VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
if not exist build-offline\asset-tests\clean mkdir build-offline\asset-tests\clean
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\Build-EmbeddedAssets.ps1 -OutputDirectory build-offline\asset-tests\resources
if errorlevel 1 exit /b 1
rc /nologo /fo build-offline\asset-tests\ArcticAssets.res build-offline\asset-tests\resources\ArcticAssets.rc
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /MD /DNOMINMAX /I. /Ithird_party\imgui tests\Embedded_Assets_Test.cpp Catalogue_Images.cpp Catalogue_Images_Dx11.cpp build-offline\asset-tests\ArcticAssets.res /Fo:build-offline\asset-tests\ /Fe:build-offline\asset-tests\embedded_assets_test.exe /link d3d11.lib windowscodecs.lib ole32.lib
if errorlevel 1 exit /b 1
pushd build-offline\asset-tests\clean
..\embedded_assets_test.exe
set "ARCTIC_RESULT=%errorlevel%"
popd
exit /b %ARCTIC_RESULT%
