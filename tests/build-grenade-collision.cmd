@echo off
setlocal
cd /d "%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "ARCTIC_VS=%%i"
if not defined ARCTIC_VS exit /b 1
call "%ARCTIC_VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
if not exist tests\grenade-bin mkdir tests\grenade-bin
cl /nologo /O2 /MD /EHsc /std:c++17 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I. tests\Grenade_Collision_Test.cpp src\grenades\grenade_prediction.cpp src\grenades\grenade_collision_mesh.cpp /Fo:tests\grenade-bin\ /Fe:tests\grenade-bin\grenade_collision_test.exe
if errorlevel 1 exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File tests\grenade-fixtures.ps1
if errorlevel 1 exit /b 1
tests\grenade-bin\grenade_collision_test.exe tests\grenade-bin\fixtures
if errorlevel 1 exit /b 1
cl /nologo /O2 /MD /EHsc /std:c++17 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I. tests\Installed_Map_Collision_Test.cpp tests\grenade-bin\grenade_prediction.obj tests\grenade-bin\grenade_collision_mesh.obj /Fo:tests\grenade-bin\installed_map_test.obj /Fe:tests\grenade-bin\installed_map_test.exe
exit /b %errorlevel%
