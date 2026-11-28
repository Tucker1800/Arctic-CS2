@echo off
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
 echo Install Visual Studio 2022 Desktop development with C++ and the Windows SDK.
 exit /b 1
)
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "ARCTIC_VS=%%i"
if not defined ARCTIC_VS exit /b 1
call "%ARCTIC_VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
if /I "%~1"=="Release" goto build_release
if /I "%~1"=="Beta" goto build_beta
if /I "%~1"=="Both" goto build_both
if "%~1"=="" goto build_both
echo Usage: Build-X64.cmd [Release^|Beta^|Both]
exit /b 2
:build_both
call :compile Release
if errorlevel 1 exit /b %errorlevel%
goto build_beta
:build_release
call :compile Release
exit /b %errorlevel%
:build_beta
call :compile Beta
exit /b %errorlevel%
:compile
msbuild Arctic-CS2-Internal.sln /m /t:Rebuild /p:Configuration=%~1 /p:Platform=x64
exit /b %errorlevel%
