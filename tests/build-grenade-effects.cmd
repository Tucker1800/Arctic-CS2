@echo off
setlocal
cd /d "%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "ARCTIC_VS=%%i"
if not defined ARCTIC_VS exit /b 1
call "%ARCTIC_VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
if not exist tests\grenade-bin mkdir tests\grenade-bin
cl /nologo /O2 /MD /EHsc /std:c++17 /DNOMINMAX /I. tests\Grenade_Effects_Test.cpp src\grenades\grenade_effects.cpp /Fo:tests\grenade-bin\ /Fe:tests\grenade-bin\grenade_effects_test.exe
if errorlevel 1 exit /b 1
tests\grenade-bin\grenade_effects_test.exe
exit /b %errorlevel%
